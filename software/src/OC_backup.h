#ifndef OC_BACKUP_H_
#define OC_BACKUP_H_

#include <stdint.h>

// A text that stays in flash: Teensy 4 copies plain literals into RAM1
#define FL(text) ([]() -> const char * { static const char t[] PROGMEM = text; return t; }())

namespace OC {

// Backup and Restore of all settings files (*.CFG, *.DAT, *.SCL), from the main
// menu. Internal: one copy on the SD card, or in flash without one. External: to and from a
// computer by USB serial, with the web page padbangers.com/oc. The page can also
// start it by itself, without the menu, and it can open Files: list, read and
// write any file, in flash (LFS) and on the SD card.
// Everything runs in small steps from the main loop, the module keeps playing.
namespace Backup {

enum State : uint8_t {
  IDLE,
  RUNNING,   // copying files inside the module
  USB_WAIT,  // External is open, no computer has called yet
  USB_READY, // the computer is connected
  DONE,
  FAILED,
};

int InternalFiles(); // how many files the internal backup holds, 0 = none

void StartInternal(bool restore);
void StartUsb(bool restore);
// Leaves the page. Restarts the module if files were restored: what is in
// memory is outdated then and must not be saved over them.
void Stop();

State state();
inline bool active() { return state() != IDLE; }
bool usb_active();      // the serial port belongs to the transfer
bool remote();          // started by the computer
bool is_restore();
bool is_files();        // the computer reads and writes single files
bool can_cancel();
int file_number();      // of the file in progress, from 1
int file_count();       // 0 = not known
const char *message();  // file name, or why it failed

void Poll();
void restart(); // the module

// While no transfer runs, everything received goes through here. True: it was
// part of a call by the computer, a line that starts with @, and is used up.
// refused: why a transfer can't start now, or null.
bool Listen(char c, const char *refused);

} // namespace Backup
} // namespace OC

#endif // OC_BACKUP_H_
