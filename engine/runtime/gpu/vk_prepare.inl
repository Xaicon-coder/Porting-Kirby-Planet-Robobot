// How far the shaders known at startup are (the "preparing graphics" screen, runtime/prepare.cpp). Part of vulkan.cpp.
void vk_prepare_end() {  // the game starts
    std::lock_guard<std::mutex> lk(pipe_mtx);
    prep_in_game = true;
}
void vk_prepare_progress(u32 *done, u32 *total) {
    u32 d = 0, t = 0;
    {
        std::lock_guard<std::mutex> lk(pipe_mtx);
        for (const auto &p : pipe_cache)
            if (p.second->known) t++, d += p.second->state == 2;
    }
    {
        std::lock_guard<std::recursive_mutex> lk(vk_mtx);
        for (const auto &k : vk_cache) t++, d += k.second->done;
    }
    *done = prep_stopped ? t : d;  // (nothing more to wait for)
    *total = t;
}
