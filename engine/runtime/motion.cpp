#include "motion.h"

#include <algorithm>
#include <cmath>
#include <mutex>

#include "platform.h"
#include "settings.h"

namespace motion {

// ---------------------------------------------------------------- frames
Vec from_gamepad(const float v[3]) { return {-v[0], v[1], -v[2]}; }

Vec from_phone(const float v[3], SDL_DisplayOrientation o) {
    float right = v[0], up = v[1];
    switch (o) {
    case SDL_ORIENTATION_LANDSCAPE: right = -v[1], up = v[0]; break;  // (the phone's right side is up)
    case SDL_ORIENTATION_LANDSCAPE_FLIPPED: right = v[1], up = -v[0]; break;
    case SDL_ORIENTATION_PORTRAIT_FLIPPED: right = -v[0], up = -v[1]; break;
    default: break;
    }
    return {-right, v[2], up};
}

// ---------------------------------------------------------------- the console
static void multiply(const float a[4], const float b[4], float out[4]) {
    const float r[4] = {a[0] * b[0] - a[1] * b[1] - a[2] * b[2] - a[3] * b[3], a[0] * b[1] + a[1] * b[0] + a[2] * b[3] - a[3] * b[2],
                        a[0] * b[2] - a[1] * b[3] + a[2] * b[0] + a[3] * b[1], a[0] * b[3] + a[1] * b[2] - a[2] * b[1] + a[3] * b[0]};
    std::copy(r, r + 4, out);
}
// v, given in the frame before the rotation q, in the frame after it
static Vec in_frame(const float q[4], const Vec &v) {
    const float inverse[4] = {q[0], -q[1], -q[2], -q[3]}, p[4] = {0, v.x, v.y, v.z};
    float r[4];
    multiply(inverse, p, r);
    multiply(r, q, r);
    return {r[1], r[2], r[3]};
}

Sample Console::advance(float dt) {
    constexpr float kSmooth = 0.07f;  // seconds: a hand, not a jump
    constexpr float kDegrees = 57.29578f;
    const float k = 1 - std::exp(-dt / kSmooth);
    for (int i = 0; i < 2; i++) {
        now_[i] += (want_[i] - now_[i]) * k;
        if (std::fabs(want_[i] - now_[i]) < 1e-4f) now_[i] = want_[i];
    }
    // one turn about an axis lying in the touch screen: x (left) tips the top edge down, z (the hinge) the right one
    const float x = now_[0] * kMaxTilt / kDegrees, z = now_[1] * kMaxTilt / kDegrees, angle = std::sqrt(x * x + z * z);
    const float s = angle > 1e-6f ? std::sin(angle / 2) / angle : 0.5f;
    const float q[4] = {std::cos(angle / 2), x * s, 0, z * s}, before[4] = {q_[0], -q_[1], -q_[2], -q_[3]};
    float turn[4];
    multiply(before, q, turn);
    std::copy(q, q + 4, q_);
    const float rate = dt > 0 ? 2 * kDegrees / dt : 0;
    Sample out{in_frame(q, real_.accel), in_frame(q, real_.gyro)};
    out.gyro.x += turn[1] * rate, out.gyro.y += turn[2] * rate, out.gyro.z += turn[3] * rate;
    return out;
}

Vec Bias::correct(const Vec &v, float dt) {
    constexpr float kStill = 1, kMost = 3, kSeconds = 1;  // degrees per second: how much it wavers, how far off it may be
    if (!n_) low_ = high_ = v, sum_ = {}, time_ = 0;
    low_ = {std::min(low_.x, v.x), std::min(low_.y, v.y), std::min(low_.z, v.z)};
    high_ = {std::max(high_.x, v.x), std::max(high_.y, v.y), std::max(high_.z, v.z)};
    sum_ = {sum_.x + v.x, sum_.y + v.y, sum_.z + v.z};
    n_++, time_ += dt;
    if (high_.x - low_.x > kStill || high_.y - low_.y > kStill || high_.z - low_.z > kStill) {
        n_ = 0;
    } else if (time_ >= kSeconds) {
        const Vec mean{sum_.x / n_, sum_.y / n_, sum_.z / n_};
        if (std::fabs(mean.x) < kMost && std::fabs(mean.y) < kMost && std::fabs(mean.z) < kMost) bias_ = mean;
        n_ = 0;
    }
    return {v.x - bias_.x, v.y - bias_.y, v.z - bias_.z};
}

// ---------------------------------------------------------------- the running game
static std::mutex m;  // console
static Console console;

// (UI thread)
static SDL_Gamepad *sensing;  // the gamepad whose sensors are on
static SDL_JoystickID sensing_id;  // (another one may get the address of one taken away)
static SDL_Sensor *phone_gyro, *phone_accel;
static Vec gyro_sum, accel_last{0, -1, 0};
static int gyro_count;
static bool have_accel;
static Uint64 gyro_seen;
static Vec gyro_now;
static Bias bias;

static void forget() {
    gyro_sum = gyro_now = {}, accel_last = {0, -1, 0};
    gyro_count = 0, have_accel = false, gyro_seen = 0, bias = {};
}

static void add(bool gyro, const Vec &v) {
    if (gyro) {
        constexpr float kDegrees = 57.29578f;
        gyro_sum = {gyro_sum.x + v.x * kDegrees, gyro_sum.y + v.y * kDegrees, gyro_sum.z + v.z * kDegrees};
        gyro_count++;
    } else {  // (SDL gives what holds the device up: gravity's opposite)
        accel_last = {-v.x / SDL_STANDARD_GRAVITY, -v.y / SDL_STANDARD_GRAVITY, -v.z / SDL_STANDARD_GRAVITY};
        have_accel = true;
    }
}

bool handle_event(const SDL_Event &ev) {
    if (ev.type == SDL_EVENT_GAMEPAD_SENSOR_UPDATE) {
        if (sensing && ev.gsensor.which == sensing_id &&
            (ev.gsensor.sensor == SDL_SENSOR_GYRO || ev.gsensor.sensor == SDL_SENSOR_ACCEL))
            add(ev.gsensor.sensor == SDL_SENSOR_GYRO, from_gamepad(ev.gsensor.data));
        return true;
    }
    if (ev.type == SDL_EVENT_SENSOR_UPDATE) {
        const bool gyro = phone_gyro && ev.sensor.which == SDL_GetSensorID(phone_gyro);
        if (!sensing && (gyro || (phone_accel && ev.sensor.which == SDL_GetSensorID(phone_accel))))
            add(gyro, from_phone(ev.sensor.data, SDL_GetCurrentDisplayOrientation(SDL_GetPrimaryDisplay())));
        return true;
    }
    return false;
}

// the sensors are on only while the game reads them: they cost battery, and a wireless gamepad's bandwidth
static void choose(bool on, SDL_Gamepad *pad) {
    SDL_Gamepad *const want = on && pad && SDL_GamepadHasSensor(pad, SDL_SENSOR_GYRO) ? pad : nullptr;
    const SDL_JoystickID id = want ? SDL_GetGamepadID(want) : 0;
    if (id != sensing_id) {
        if (sensing && sensing == pad && SDL_GetGamepadID(pad) == sensing_id)  // (not one taken away)
            SDL_SetGamepadSensorEnabled(sensing, SDL_SENSOR_GYRO, false), SDL_SetGamepadSensorEnabled(sensing, SDL_SENSOR_ACCEL, false);
        sensing = want, sensing_id = id;
        if (sensing && !SDL_SetGamepadSensorEnabled(sensing, SDL_SENSOR_GYRO, true)) LOG("motion: %s\n", SDL_GetError());
        if (sensing && SDL_GamepadHasSensor(sensing, SDL_SENSOR_ACCEL)) SDL_SetGamepadSensorEnabled(sensing, SDL_SENSOR_ACCEL, true);
        forget();
    }
#if HOST_MOBILE
    const bool phone = on && !sensing;
    static bool failed;
    if (phone && !phone_gyro && !failed) {
        int n = 0;
        SDL_SensorID *ids = SDL_InitSubSystem(SDL_INIT_SENSOR) ? SDL_GetSensors(&n) : nullptr;
        for (int i = 0; i < n; i++) {
            const SDL_SensorType t = SDL_GetSensorTypeForID(ids[i]);
            if (t == SDL_SENSOR_GYRO && !phone_gyro) phone_gyro = SDL_OpenSensor(ids[i]);
            if (t == SDL_SENSOR_ACCEL && !phone_accel) phone_accel = SDL_OpenSensor(ids[i]);
        }
        SDL_free(ids);
        failed = !phone_gyro;
        forget();
        LOG("motion: the phone's gyroscope %s\n", failed ? "is not there" : "is on");
    } else if (!phone && phone_gyro) {
        SDL_CloseSensor(phone_gyro), phone_gyro = nullptr;
        if (phone_accel) SDL_CloseSensor(phone_accel), phone_accel = nullptr;
        SDL_QuitSubSystem(SDL_INIT_SENSOR);
        forget();
    }
#endif
}

void poll(bool wanted, SDL_Gamepad *pad, SDL_Window *window, float x, float y, bool mouse) {
    choose(wanted && g_settings.motion, pad);
    const Uint64 now = SDL_GetTicks();
    if (gyro_count) {
        const Vec mean{gyro_sum.x / gyro_count, gyro_sum.y / gyro_count, gyro_sum.z / gyro_count};
        gyro_now = bias.correct(mean, gyro_seen ? std::min(0.1f, (now - gyro_seen) / 1000.0f) : 0);
        gyro_sum = {}, gyro_count = 0, gyro_seen = now;
    } else if (now - gyro_seen > 100) {
        gyro_now = {};  // (no news: it does not go on turning)
    }

    const float dead = g_settings.deadzone / 100.0f, length = std::sqrt(x * x + y * y);
    const float scale = length > dead ? std::min(1.0f, (length - dead) / (1 - dead)) / length : 0;
    x *= scale, y *= scale;
    static bool dragging;
    static float from_x, from_y;
    float mx, my;
    const bool held = wanted && mouse && (SDL_GetMouseState(&mx, &my) & SDL_BUTTON_RMASK) && SDL_GetMouseFocus() == window;
    if (held && !dragging) from_x = mx, from_y = my;
    if (held) {
        int w = 0, h = 0;
        SDL_GetWindowSize(window, &w, &h);
        const float reach = std::max(1.0f, h * 0.3f);
        x += (mx - from_x) / reach, y -= (my - from_y) / reach;
    }
    dragging = held;

    std::lock_guard<std::mutex> lk(m);
    console.real(have_accel ? Sample{accel_last, gyro_now} : Sample{{0, -1, 0}, gyro_now});
    console.tilt(wanted ? std::clamp(x, -1.0f, 1.0f) : 0, wanted ? std::clamp(y, -1.0f, 1.0f) : 0);
}

Sample next(float dt) {
    std::lock_guard<std::mutex> lk(m);
    return console.advance(dt);
}

}  // namespace motion
