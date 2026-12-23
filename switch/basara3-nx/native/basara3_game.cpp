// Sengoku Basara 3 Utage (S3HJ08): what the libraries cannot know about this game.
//
// The scheduler's globals, from `libdol-nx/tools/wiinx-scan os-globals
// disc/sys/main.dol` (found at SelectThread, 0x805C295C). The SDK's VI, GX,
// AX, DSP and other variables are in ../globals.json.
#include "guest_os_layout.h"

namespace {

RuntimeGuestOs::Layout GuestOsLayout() {
    RuntimeGuestOs::Layout layout;
    layout.run_queue = 0x8097EC30u;
    layout.run_queue_bits = 0x808F3A60u;
    layout.reschedule = 0x808F3A5Cu;
    layout.scheduler_disable_count = 0x808F3A58u;
    layout.default_thread = 0x8097E918u;
    layout.idle_thread = 0x8097ED30u;
    layout.interrupt_handler_table_ptr = 0x808F3A30u;
    layout.alarm_queue_r13_offset = 0x00006B48u;
    layout.load_context = 0x805BB490u;
    // switch_thread_callback_ptr: not confirmed by the scanner, so left out
    return layout;
}

struct Install {
    Install() { RuntimeGuestOs::install(GuestOsLayout()); }
};
const Install g_install;

}  // namespace
