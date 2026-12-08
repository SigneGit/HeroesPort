#include "app/app.h"
#include "kernel/kernel.h"
#include "player_options.h"
#include "region.h"
#include "save_migration.h"
#include "kernel/crypto.h"
#include "core/log.h"
void HeroesKeyboardPad(int port,input::Pad& pad);

namespace {
void Loaded() {
    heroes::pal_image = (kernel::R32(0x00010128) ^ 0xa8fc57abu) == 0x00055ce1;
    // The host mounts the user's imported files on private virtual storage.
    // Change the loaded certificate's media policy only; never change the XBE file.
    const uint32_t certificate = kernel::R32(0x00010118);
    kernel::W32(certificate + 0x9c, 1);
    kernel::W32(certificate + 0x1d8, kernel::R32(certificate + 0x1d8) & ~1u);
    // Do this on normal game startup, independent of the launcher or Xemu.
    // The image has been verified and mapped before this callback runs.
    if(kernel::R32(certificate) >= 0xD0) {
        uint8_t title_key[16];
        crypto::DeriveTitleSignatureKey(static_cast<const uint8_t*>(kernel::HostPtr(certificate+0xC0)),title_key);
        const auto hdd=app::ExeDir()/(app::Instance()>1 ? L"hdd"+std::to_wstring(app::Instance()) : L"hdd");
        const auto result=heroes::MigrateLegacySaves(hdd,app::ExeDir()/L"save-backups",title_key);
        if(result.migrated) LOGR("heroes: migrated %u legacy PC saves; originals retained in save-backups",result.migrated);
        if(result.errors) LOGE("heroes: %u legacy save migration errors; original data retained",result.errors);
    }
}
}
const app::GameInfo app::kGame = {
    .title = L"Dungeons & Dragons: Heroes",
    .short_title = L"D&D Heroes",
    .name = L"DDHeroes",
    .log = "heroes",
    .settings = "heroes-settings.toml",
    .splash = L"heroes-splash",
    .missing = L"Provide your legally acquired D&D Heroes Xbox image or its verified imported files in assets.",
    .images = {{"default.xbe", "Heroes"}},
    .options = {{"show_fps",&heroes::show_fps,nullptr},{"controller_rumble",&heroes::rumble_enabled,nullptr},
                {"stick_deadzone_percent",nullptr,&heroes::deadzone_percent}},
    .load = heroes::LoadOptions,
    .save = heroes::SaveOptions,
    .init = nullptr,
    .loaded = Loaded,
    .window = heroes::InitializeCursor,
    .message = heroes::WindowMessage,
    .ui = heroes::DrawOptions,
    .pad = HeroesKeyboardPad,
    .rumble = heroes::Rumble,
    .releases = {
        {"default.xbe", "0bb472b7e78e98635b59e31a431b9167e223e035"}, // usa
        {"default.xbe", "edd86dc932836f76ab07bb69c9c1657977d5b791"}, // europe
        {"default.xbe", "caa8ee15199e8636b87e5d26affc3f0406b92f5d"}, // france
        {"default.xbe", "feebbc708a0cf75ad2f941dc63a7a0f5c8ed12c3"}, // italy
        {"default.xbe", "5a8f279b3d56443a53567d41afa1eac2c6e58c4b"}, // spain
    },
};
