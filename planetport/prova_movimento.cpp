// Prova dei comandi di movimento (engine/runtime/motion.cpp), senza sensori veri: i numeri che il gioco riceve devono
// essere quelli di un 3DS mosso davvero nello stesso modo. Vedi prova_movimento.py.
#include <cmath>
#include <cstdio>

#include "menu_stick.h"
#include "motion.h"
#include "settings.h"

Settings g_settings;
Settings::Settings() {}
extern "C++" void rt_log(const char *, ...) {}

using namespace motion;
static int errori;
static void controlla(bool vero, const char *cosa) {
    printf("  %s  %s\n", vero ? "ok    " : "ERRORE", cosa);
    errori += !vero;
}
static bool vicini(const Vec &a, const Vec &b, float quanto) {
    return std::fabs(a.x - b.x) < quanto && std::fabs(a.y - b.y) < quanto && std::fabs(a.z - b.z) < quanto;
}
constexpr float kPasso = 1.0f / 101, kGradi = 57.29578f;

// Come fa un gioco: segue la gravità con il solo giroscopio, dg/dt = -w x g
static Vec segui(Vec g, const Vec &w) {
    for (int i = 0; i < 20; i++) {
        const float k = kPasso / 20 / kGradi;
        g = {g.x - (w.y * g.z - w.z * g.y) * k, g.y - (w.z * g.x - w.x * g.z) * k, g.z - (w.x * g.y - w.y * g.x) * k};
    }
    return g;
}

int main() {
    {
        Console c;
        const Sample s = c.advance(kPasso);
        controlla(vicini(s.accel, {0, -1, 0}, 1e-6f) && vicini(s.gyro, {0, 0, 0}, 1e-6f), "ferma sul tavolo");
    }
    const float seno = std::sin(Console::kMaxTilt / kGradi), coseno = std::cos(Console::kMaxTilt / kGradi);
    const struct { float destra, avanti; Vec g; const char *nome; } casi[] = {
        {1, 0, {-seno, -coseno, 0}, "levetta a destra: scende il lato destro"},
        {-1, 0, {seno, -coseno, 0}, "levetta a sinistra: scende il lato sinistro"},
        {0, 1, {0, -coseno, seno}, "levetta in su: scende il lato alto"},
        {0, -1, {0, -coseno, -seno}, "levetta in giù: scende il lato basso"}};
    for (auto &caso : casi) {
        Console c;
        c.tilt(caso.destra, caso.avanti);
        Vec g{0, -1, 0};
        Sample s;
        bool insieme = true;
        for (int i = 0; i < 101; i++) {
            s = c.advance(kPasso);
            g = segui(g, s.gyro);
            insieme &= vicini(g, s.accel, 0.02f);
        }
        controlla(vicini(s.accel, caso.g, 0.002f), caso.nome);
        controlla(insieme, "    il giroscopio racconta lo stesso movimento");
        c.tilt(0, 0);
        for (int i = 0; i < 101; i++) g = segui(g, (s = c.advance(kPasso)).gyro);
        controlla(vicini(s.accel, {0, -1, 0}, 0.002f) && vicini(g, {0, -1, 0}, 0.02f), "    lasciata, torna diritta");
    }
    {  // un sensore vero più la levetta: due movimenti insieme
        Console c;
        c.tilt(1, 0);
        Vec g{0, -1, 0}, vera{0, -1, 0};
        Sample s;
        const Vec gira{30, 0, 0};
        for (int i = 0; i < 101; i++) {
            vera = segui(vera, gira);
            c.real({vera, gira});
            g = segui(g, (s = c.advance(kPasso)).gyro);
        }
        controlla(vicini(g, s.accel, 0.03f), "controller e levetta insieme");
    }
    {
        // SDL dà quello che regge l'oggetto: appoggiato con la faccia in su, un controller ha +y e un telefono +z
        const float pad[3] = {0, 1, 0}, tel[3] = {0, 0, 1};
        controlla(vicini(from_gamepad(pad), {0, 1, 0}, 1e-6f) && vicini(from_phone(tel, SDL_ORIENTATION_LANDSCAPE), {0, 1, 0}, 1e-6f),
                  "la faccia è quella dello schermo");
        // tenuto in piedi in orizzontale: l'alto dello schermo è il lato destro del telefono, o il sinistro se è girato
        const float dx[3] = {1, 0, 0}, sx[3] = {-1, 0, 0}, su[3] = {0, 1, 0};
        controlla(vicini(from_phone(dx, SDL_ORIENTATION_LANDSCAPE), {0, 0, 1}, 1e-6f) &&
                      vicini(from_phone(sx, SDL_ORIENTATION_LANDSCAPE_FLIPPED), {0, 0, 1}, 1e-6f) &&
                      vicini(from_phone(su, SDL_ORIENTATION_PORTRAIT), {0, 0, 1}, 1e-6f), "il telefono in orizzontale e in verticale");
    }
    {
        Bias b;
        Vec v;
        for (int i = 0; i < 180; i++) v = b.correct({1.2f + (i % 2) * 0.1f, -0.8f, 0.3f}, 1 / 60.0f);
        controlla(vicini(v, {0, 0, 0}, 0.2f), "un giroscopio che non segna zero viene corretto");
        for (int i = 0; i < 180; i++) v = b.correct({20, 0, 0}, 1 / 60.0f);
        controlla(v.x > 15, "un movimento lento e regolare non viene scambiato per un errore");
    }
    {  // un controller finto con i sensori: dall'evento di SDL al 3DS
        SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
        SDL_Init(SDL_INIT_GAMEPAD);
        const SDL_VirtualJoystickSensorDesc sensori[] = {{SDL_SENSOR_GYRO, 250}, {SDL_SENSOR_ACCEL, 250}};
        SDL_VirtualJoystickDesc d;
        SDL_INIT_INTERFACE(&d);
        d.type = SDL_JOYSTICK_TYPE_GAMEPAD, d.naxes = SDL_GAMEPAD_AXIS_COUNT, d.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
        d.nsensors = 2, d.sensors = sensori;
        d.SetSensorsEnabled = [](void *, bool) { return true; };
        const SDL_JoystickID id = SDL_AttachVirtualJoystick(&d);
        SDL_Gamepad *pad = SDL_OpenGamepad(id);
        SDL_Joystick *j = SDL_GetGamepadJoystick(pad);
        Sample s;
        bool prima_spento = !SDL_GamepadSensorEnabled(pad, SDL_SENSOR_GYRO);
        const auto passa = [&](bool serve, float gradi) {
            for (int i = 0; i < 6; i++) {
                poll(serve, pad, nullptr, 0, 0, false);
                const float g[3] = {0, 0, gradi / kGradi}, a[3] = {0, SDL_STANDARD_GRAVITY, 0};
                SDL_SendJoystickVirtualSensorData(j, SDL_SENSOR_GYRO, SDL_GetTicksNS(), g, 3);
                SDL_SendJoystickVirtualSensorData(j, SDL_SENSOR_ACCEL, SDL_GetTicksNS(), a, 3);
                for (SDL_Event e; SDL_PollEvent(&e);) handle_event(e);
                poll(serve, pad, nullptr, 0, 0, false);
                s = next(kPasso);
            }
        };
        passa(false, 50);
        controlla(prima_spento && !SDL_GamepadSensorEnabled(pad, SDL_SENSOR_GYRO) && vicini(s.gyro, {0, 0, 0}, 1e-6f),
                  "il giroscopio del controller resta spento finché il gioco non lo chiede");
        passa(true, 50);
        controlla(vicini(s.gyro, {0, 0, -50}, 0.01f) && vicini(s.accel, {0, -1, 0}, 0.001f), "poi il gioco segue il controller");
        g_settings.motion = false;
        passa(true, 50);
        controlla(vicini(s.gyro, {0, 0, 0}, 1e-6f), "spento dalle impostazioni non fa niente");
        {  // la levetta nei menu: un passo per spinta, poi piano se resta premuta
            MenuStick m;
            Uint64 ora = 1000;
            const auto asse = [&](SDL_GamepadAxis quale, int v) {
                SDL_SetJoystickVirtualAxis(j, quale, (Sint16)v);
                SDL_UpdateGamepads();
                SDL_Event e{};
                e.type = SDL_EVENT_GAMEPAD_AXIS_MOTION;
                e.gaxis.which = id, e.gaxis.axis = quale, e.gaxis.value = (Sint16)v;
                return m.event(e, ora);
            };
            const auto Y = SDL_GAMEPAD_AXIS_LEFTY, X = SDL_GAMEPAD_AXIS_LEFTX;
            int passi = 0;
            for (int i = 0; i < 100; i++) passi += asse(X, i % 7 * 900) != MenuStick::NONE, passi += asse(Y, 19000 + i % 9 * 1500) != MenuStick::NONE;
            controlla(passi == 1, "una spinta che trema è un passo solo");
            passi = 0;
            for (int ms = 0; ms < 1000; ms += 10, ora += 10) passi += m.held(ora) == MenuStick::DOWN;
            controlla(passi == 3, "tenuta premuta per un secondo, altri tre passi");
            asse(Y, 0);
            controlla(!m.pushed() && !m.held(ora + 9999), "lasciata, si ferma");
            controlla(asse(Y, -30000) == MenuStick::UP && asse(Y, 30000) == MenuStick::DOWN, "girata dall'altra parte, un passo dall'altra parte");
            asse(Y, 0);
            controlla(asse(X, 15000) == MenuStick::NONE && asse(X, 25000) == MenuStick::RIGHT, "una spinta leggera non conta");
            SDL_SetJoystickVirtualAxis(j, X, 0);
            SDL_UpdateGamepads();
            controlla(!m.held(ora + 9999), "si ferma anche se il rilascio non è arrivato al menu");
        }
        SDL_CloseGamepad(pad);
        SDL_Quit();
    }
    puts(errori ? "ERRORE" : "PROVA SUPERATA");
    return errori != 0;
}
