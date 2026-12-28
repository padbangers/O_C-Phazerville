#include <Arduino.h>
#include "OC_backup.h"
#include "OC_strings.h"
#include "PhzConfig.h"

namespace OC {
// OC_apps.cpp: settings of the full screen apps, EEPROM <-> file
bool ExportAppData(FS &fs, const char *filename);
bool ImportAppData(FS &fs, const char *filename);

namespace Backup {

using PhzConfig::myfs;

static constexpr int MAX_FILES = 120; // 100 banks and the others
static constexpr size_t NAME_SIZE = 20;
static constexpr size_t CHUNK = 256;
static const char * const DIR_BACKUP = "/BACKUP";
static const char * const DIR_NEW = "/BAKNEW";
static const char * const DIR_OLD = "/BAKOLD";
static const char * const TEMP_FILE = "RESTORE.TMP";
static const char * const APP_DATA_FILE = "APPDATA.DAT"; // exists only during a transfer

struct Entry {
  char name[NAME_SIZE];
  bool sd;
};
static DMAMEM Entry entries[MAX_FILES];
static DMAMEM char line[CHUNK * 2 + 32];
static DMAMEM uint8_t buffer[CHUNK];

static State state_ = IDLE;
static bool usb = false;
static bool restoring = false;
static bool files_mode = false;   // single files, neither backup nor restore
static bool remote_ = false;      // started by the computer
static bool restored_any = false; // files were replaced: restart needed
static int count = 0, current = 0;
static File in, out;
static size_t line_len = 0;
static char text[24];
static uint32_t done_ms = 0;
static uint32_t heard_ms = 0;     // remote: the computer was last there
static bool in_call = false;      // Listen(): within a line that starts with @

// the file being received
static char put_name[NAME_SIZE];
static DMAMEM char put_path[256];  // Files: where it goes
static bool put_sd = false;
static bool checking = false;     // Files: reading back what was written
static uint32_t put_size = 0, put_crc = 0, crc = 0, moved = 0;

State state() { return state_; }
bool usb_active() { return usb && state_ != IDLE; }
bool remote() { return remote_ && state_ != IDLE; }
bool is_restore() { return restoring; }
bool is_files() { return files_mode && state_ != IDLE; }
bool can_cancel() { return !(state_ == RUNNING && restoring); }
int file_number() { return current; }
int file_count() { return count; }
const char *message() { return text; }

FLASHMEM __attribute__((noinline)) static void set_text(const char *s) {
  strncpy(text, s, sizeof(text) - 1);
  text[sizeof(text) - 1] = 0;
}
FLASHMEM __attribute__((noinline)) static uint32_t crc32(uint32_t c, const uint8_t *data, size_t n) {
  c = ~c;
  while (n--) {
    c ^= *data++;
    for (int i = 0; i < 8; ++i) c = (c >> 1) ^ (0xEDB88320u & -(c & 1));
  }
  return ~c;
}

// Only plain names of settings files; everything else stays untouched
FLASHMEM __attribute__((noinline)) static bool valid_name(const char *name) {
  const size_t n = strlen(name);
  if (n < 5 || n >= NAME_SIZE) return false;
  for (size_t i = 0; i < n - 4; ++i) {
    const char c = name[i];
    if (!((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_')) return false;
  }
  const char *ext = name + n - 4;
  return !strcmp(ext, FL(".DAT")) || !strcmp(ext, FL(".CFG")) || !strcmp(ext, FL(".SCL"));
}

// Presets and settings are used from the SD card if there is one. Only the
// Hemisphere app always keeps its presets in flash.
FLASHMEM __attribute__((noinline)) static bool on_sd(const char *name) {
  return SDcard_Ready && strcmp(name, FL("HEM_PRESETS.DAT")) != 0;
}
FLASHMEM __attribute__((noinline)) static FS &fs_of(bool sd) {
  if (sd) return SD;
  return myfs;
}

// The internal backup: on the SD card if there is one, there is more space
static FS &backup_fs() { return fs_of(SDcard_Ready); }

FLASHMEM __attribute__((noinline)) static bool collect(FS &fs, const char *path, bool sd) {
  File dir = fs.open(path);
  if (!dir) return true;
  bool ok = true;
  while (File f = dir.openNextFile()) {
    const char *name = f.name();
    if (!f.isDirectory() && valid_name(name)) {
      bool known = false;
      for (int i = 0; i < count && !known; ++i) known = !strcmp(entries[i].name, name);
      if (!known) {
        if (count < MAX_FILES) {
          strcpy(entries[count].name, name);
          entries[count++].sd = sd;
        } else ok = false;
      }
    }
    f.close();
  }
  dir.close();
  return ok;
}
// The files in use: from the SD card, and those that are only in flash
FLASHMEM __attribute__((noinline)) static bool collect_settings() {
  count = 0;
  bool ok = ExportAppData(fs_of(on_sd(APP_DATA_FILE)), APP_DATA_FILE);
  if (SDcard_Ready) {
    // first in flash what is always read from there
    if (myfs.exists(FL("HEM_PRESETS.DAT"))) {
      strcpy(entries[count].name, FL("HEM_PRESETS.DAT"));
      entries[count++].sd = false;
    }
    ok = collect(SD, FL("/"), true) && ok;
  }
  return collect(myfs, FL("/"), false) && ok;
}

FLASHMEM __attribute__((noinline)) static void remove_dir(const char *path) {
  FS &fs = backup_fs();
  char full[40];
  // a few passes: removing while listing may skip entries
  for (int pass = 0; pass < 8 && fs.exists(path); ++pass) {
    File dir = fs.open(path);
    if (dir) {
      while (File f = dir.openNextFile()) {
        snprintf(full, sizeof(full), FL("%s/%s"), path, f.name());
        f.close();
        fs.remove(full);
      }
      dir.close();
    }
    fs.rmdir(path);
  }
}

FLASHMEM __attribute__((noinline)) static void close_files() {
  if (in) in.close();
  if (out) out.close();
}
// Removes what is only needed during a transfer
FLASHMEM __attribute__((noinline)) static void cleanup() {
  close_files();
  if (restoring || files_mode) {
    myfs.remove(TEMP_FILE);
    if (SDcard_Ready) SD.remove(TEMP_FILE);
  } else {
    fs_of(on_sd(APP_DATA_FILE)).remove(APP_DATA_FILE);
    remove_dir(DIR_NEW); // of a backup that was not finished
  }
}
// What was written can be read again: errors may show up only on closing
FLASHMEM __attribute__((noinline)) static bool verified(FS &fs, const char *path, uint32_t size, uint32_t sum) {
  File f = fs.open(path);
  if (!f) return false;
  uint32_t total = 0, c = 0;
  for (int n; total <= size && (n = f.read(buffer, CHUNK)) > 0; total += n) c = crc32(c, buffer, n);
  f.close();
  return total == size && c == sum;
}
FLASHMEM __attribute__((noinline)) static void fail(const char *why) {
  cleanup();
  set_text(why);
  state_ = FAILED;
}
FLASHMEM __attribute__((noinline)) static void finish() {
  cleanup();
  state_ = DONE;
  done_ms = millis();
}
FLASHMEM __attribute__((noinline)) static void restart() {
  Serial.flush();
  delay(100);
  SCB_AIRCR = 0x05FA0004;
  while (true) { }
}

// Puts the received or copied file in place of the current one
FLASHMEM __attribute__((noinline)) static bool commit_temp(const char *name) {
  FS &fs = fs_of(on_sd(name));
  if (!verified(fs, TEMP_FILE, moved, crc)) return false;
  restored_any = true;
  if (!strcmp(name, APP_DATA_FILE)) return ImportAppData(fs, TEMP_FILE);
  if (fs.rename(TEMP_FILE, name)) return true;
  fs.remove(name);
  return fs.rename(TEMP_FILE, name);
}
FLASHMEM __attribute__((noinline)) static bool open_temp(const char *name) {
  FS &fs = fs_of(on_sd(name));
  fs.remove(TEMP_FILE);
  out = fs.open(TEMP_FILE, FILE_WRITE_BEGIN);
  return bool(out);
}

FLASHMEM __attribute__((noinline)) int InternalFiles() {
  if (state_ != IDLE) return 0;
  count = 0;
  // power was lost while a new backup took the place of the old one
  FS &fs = backup_fs();
  if (!fs.exists(DIR_BACKUP) && fs.exists(DIR_OLD)) fs.rename(DIR_OLD, DIR_BACKUP);
  if (fs.exists(DIR_BACKUP)) collect(fs, DIR_BACKUP, false);
  const int n = count;
  count = 0;
  return n;
}

FLASHMEM __attribute__((noinline)) static void reset(bool restore, bool usb_) {
  usb = usb_;
  remote_ = in_call = false;
  restoring = restore;
  files_mode = checking = false;
  restored_any = false;
  count = current = 0;
  line_len = 0;
  put_name[0] = 0;
  text[0] = 0;
}

FLASHMEM __attribute__((noinline)) void StartInternal(bool restore) {
  reset(restore, false);
  if (restore) {
    collect(backup_fs(), DIR_BACKUP, false);
    if (!count) return fail(FL("No backup yet"));
  } else {
    if (!collect_settings()) return fail(FL("Can't prepare"));
    if (!count) return fail(FL("Nothing saved yet"));
    remove_dir(DIR_NEW);
    uint64_t need = 0;
    for (int i = 0; i < count; ++i) {
      File f = fs_of(entries[i].sd).open(entries[i].name);
      if (f) { need += (f.size() + 8191) & ~4095u; f.close(); } // blocks and some overhead
    }
    // (counting the free space of an SD card takes long, and it has plenty)
    if (!SDcard_Ready && myfs.usedSize() + need > myfs.totalSize()) return fail(FL("Not enough space"));
    if (!backup_fs().mkdir(DIR_NEW)) return fail(FL("Can't write"));
  }
  state_ = RUNNING;
}

FLASHMEM __attribute__((noinline)) void StartUsb(bool restore) {
  reset(restore, true);
  while (Serial.available()) Serial.read();
  state_ = USB_WAIT;
}

FLASHMEM __attribute__((noinline)) void Stop() {
  if (state_ == IDLE) return;
  cleanup();
  if (usb && state_ != DONE) Serial.println(FL("@bye"));
  if (restored_any) restart();
  state_ = IDLE;
}

// One step of copying inside the module
FLASHMEM __attribute__((noinline)) static void copy_step() {
  FS &fs = backup_fs();
  if (!in) { // next file
    if (current >= count) {
      if (!restoring) { // the new backup takes the place of the old one
        remove_dir(DIR_OLD);
        if (fs.exists(DIR_BACKUP) && !fs.rename(DIR_BACKUP, DIR_OLD)) return fail(FL("Can't write"));
        if (!fs.rename(DIR_NEW, DIR_BACKUP)) {
          fs.rename(DIR_OLD, DIR_BACKUP);
          return fail(FL("Can't write"));
        }
        remove_dir(DIR_OLD);
      }
      return finish();
    }
    const Entry &e = entries[current++];
    char path[40];
    set_text(e.name);
    moved = crc = 0;
    if (restoring) {
      snprintf(path, sizeof(path), FL("%s/%s"), DIR_BACKUP, e.name);
      in = fs.open(path);
      if (!in || !open_temp(e.name)) return fail(FL("Can't copy"));
    } else {
      snprintf(path, sizeof(path), FL("%s/%s"), DIR_NEW, e.name);
      in = fs_of(e.sd).open(e.name);
      out = fs.open(path, FILE_WRITE_BEGIN);
      if (!in || !out) return fail(FL("Can't copy"));
    }
    return;
  }
  for (int i = 0; i < 4; ++i) {
    const int n = in.read(buffer, CHUNK);
    if (n > 0) {
      if (out.write(buffer, n) != size_t(n)) return fail(FL("Disk full?"));
      crc = crc32(crc, buffer, n);
      moved += n;
      continue;
    }
    const bool complete = moved == in.size();
    close_files();
    if (!complete) return fail(FL("Read error"));
    const char *name = entries[current - 1].name;
    char path[40];
    snprintf(path, sizeof(path), FL("%s/%s"), DIR_NEW, name);
    if (restoring ? !commit_temp(name) : !verified(fs, path, moved, crc)) return fail(FL("Can't write"));
    return;
  }
}

// --- USB: lines of text. The computer asks, the module answers.
//   @hi, @connect  -> @hi backup|restore <version>
//   @list          -> @file <name> <size> ... @end
//   @get <name>    -> @d <hex> ... @end <crc32>
//   @put <name> <size> <crc32> -> @ok, then per line @d <hex> -> @ok, @end -> @ok
//   @done          -> @ok; after a restore the module restarts
// Files, only after @start files. <fs> is lfs or sd, a path starts with / and may
// hold spaces:
//   @ls <fs> <dir> -> @dir <name>, @f <size> <name> ... @end
//   @read <fs> <path> -> as @get
//   @write <fs> <size> <crc32> <path> -> as @put; any file, replaces an old one
//   @mkdir <fs> <path>, @rm <fs> <path> -> @ok; a folder must be empty to go
//   @mv <fs> <path><tab><new path> -> @ok; renames or moves, never replaces
//   After @done it restarts if a settings file was changed.
// An error is answered by @err <why>.
// While no transfer is open, only these are answered, see Listen():
//   @connect       -> @hi ready <version>
//   @start backup|restore|files -> @hi backup|restore|files <version>, it is open
FLASHMEM __attribute__((noinline)) static void answer_error(const char *why) {
  if (out) out.close();
  put_name[0] = 0;
  Serial.printf(FL("@err %s\n"), why);
}
static int hex_digit(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  return -1;
}

FLASHMEM __attribute__((noinline)) static void receive_data(const char *hex) {
  if (!put_name[0]) return answer_error(FL("no file"));
  size_t n = 0;
  while (hex[0] && hex[1] && n < CHUNK) {
    const int hi = hex_digit(hex[0]), lo = hex_digit(hex[1]);
    if (hi < 0 || lo < 0) break;
    buffer[n++] = hi << 4 | lo;
    hex += 2;
  }
  if (hex[0] || !n || moved + n > put_size) return answer_error(FL("bad data"));
  // settings files start with a signature, scales are text
  if (!files_mode && moved == 0 && !strstr(put_name, FL(".SCL")) && (n < 2 || buffer[0] != 'P' || buffer[1] != 'Z'))
    return answer_error(FL("not a settings file"));
  if (out.write(buffer, n) != n) return answer_error(FL("disk full"));
  crc = crc32(crc, buffer, n);
  moved += n;
  Serial.println(FL("@ok"));
}

FLASHMEM __attribute__((noinline)) static char *split_line() { // returns what follows the command
  char *arg = strchr(line, ' ');
  if (arg) *arg++ = 0;
  else arg = line + strlen(line);
  return arg;
}
FLASHMEM __attribute__((noinline)) static const char *mode_name() { return files_mode ? FL("files") : restoring ? FL("restore") : FL("backup"); }
FLASHMEM __attribute__((noinline)) static void say_hi(const char *mode) {
  // on a line of its own: a screen capture may be on its way
  Serial.printf(FL("\n@hi %s %s\n"), mode, Strings::VERSION);
}

FLASHMEM __attribute__((noinline)) static void show_path(const char *path) {
  const char *name = strrchr(path, '/');
  set_text(name ? name + 1 : path);
  text[21] = 0; // one line of the display
}
// Takes "lfs " or "sd " off the front. Null: there is no such storage
FLASHMEM __attribute__((noinline)) static FS *split_fs(char *&arg, bool &sd) {
  sd = !strncmp(arg, FL("sd "), 3);
  if (!sd && strncmp(arg, FL("lfs "), 4)) return nullptr;
  if (sd && !SDcard_Ready) return nullptr;
  arg += sd ? 3 : 4;
  return &fs_of(sd);
}
// What is in memory would be saved over these: restart afterwards
static void settings_changed(const char *path) {
  if (valid_name(path + 1)) restored_any = true;
}
FLASHMEM __attribute__((noinline)) static bool commit_file() {
  FS &fs = fs_of(put_sd);
  settings_changed(put_path);
  if (fs.rename(TEMP_FILE, put_path)) return true;
  fs.remove(put_path);
  return fs.rename(TEMP_FILE, put_path);
}
FLASHMEM __attribute__((noinline)) static bool good_path(const char *path) {
  const size_t n = strlen(path);
  return path[0] == '/' && n > 1 && n < sizeof(put_path) && path[n - 1] != '/';
}
// @mkdir, @rm, @mv. Null: done, else why not
FLASHMEM __attribute__((noinline)) static const char *change_tree(FS &fs, bool sd, char *path) {
  char *to = strchr(path, '\t');
  if (to) *to++ = 0;
  const bool mv = line[2] == 'v';
  if (!good_path(path) || mv != !!to || (mv && !good_path(to))) return FL("bad path");

  if (line[2] == 'k') {
    if (fs.exists(path)) return FL("this name is taken");
    return fs.mkdir(path) ? nullptr : FL("can't write");
  }
  File f = fs.open(path);
  if (!f) return FL("no such file");
  const bool folder = f.isDirectory();
  f.close();
  if (!mv) {
    if (!(folder ? fs.rmdir(path) : fs.remove(path))) return folder ? FL("the folder is not empty") : FL("can't delete");
    settings_changed(path);
    return nullptr;
  }
  const size_t n = strlen(path);
  if (!strncasecmp(path, to, n) && to[n] == '/') return FL("can't move a folder into itself");
  // on the card kick.wav and KICK.WAV are the same name
  const bool same = sd && !strcasecmp(path, to);
  if (!same && fs.exists(to)) return FL("this name is taken");
  if (same) {
    fs.remove(TEMP_FILE);
    if (!fs.rename(path, TEMP_FILE)) return FL("can't rename");
    if (!fs.rename(TEMP_FILE, to)) {
      fs.rename(TEMP_FILE, path);
      return FL("can't rename");
    }
  } else if (!fs.rename(path, to)) return FL("can't rename");
  settings_changed(path);
  settings_changed(to);
  return nullptr;
}
// False: not one of these commands
FLASHMEM __attribute__((noinline)) static bool handle_files(char *arg) {
  const bool ls = !strcmp(line, FL("@ls")), read = !strcmp(line, FL("@read")), write = !strcmp(line, FL("@write"));
  const bool tree = !strcmp(line, FL("@mkdir")) || !strcmp(line, FL("@rm")) || !strcmp(line, FL("@mv"));
  if (!ls && !read && !write && !tree) return false;
  checking = false;
  if (in) in.close();
  if (out) out.close();
  put_name[0] = 0;
  bool sd;
  FS *fs = split_fs(arg, sd);
  unsigned long size = 0, sum = 0;
  if (fs && write) {
    char *end;
    size = strtoul(arg, &end, 10);
    sum = strtoul(end, &end, 16);
    arg = *end == ' ' ? end + 1 : end;
  }
  if (!fs) answer_error(FL("no such storage"));
  else if (tree) {
    const char *why = change_tree(*fs, sd, arg);
    if (why) answer_error(why);
    else Serial.println(FL("@ok"));
  }
  else if (arg[0] != '/' || strlen(arg) >= sizeof(put_path)) answer_error(FL("bad path"));
  else if (ls) {
    File dir = fs->open(arg);
    if (!dir || !dir.isDirectory()) { answer_error(FL("no such folder")); return true; }
    while (File f = dir.openNextFile()) {
      if (f.isDirectory()) Serial.printf(FL("@dir %s\n"), f.name());
      else Serial.printf(FL("@f %lu %s\n"), (unsigned long)f.size(), f.name());
      f.close();
    }
    dir.close();
    Serial.println(FL("@end"));
  } else if (read) {
    in = fs->open(arg);
    if (in && in.isDirectory()) in.close();
    if (!in) { answer_error(FL("can't read")); return true; }
    ++current;
    show_path(arg);
    crc = 0; // send_step() does the rest
  } else {
    bool folder = arg[strlen(arg) - 1] == '/';
    if (!folder && fs->exists(arg)) {
      File f = fs->open(arg);
      folder = f && f.isDirectory();
      f.close();
    }
    if (folder) { answer_error(FL("this is a folder")); return true; }
    fs->remove(TEMP_FILE);
    out = fs->open(TEMP_FILE, FILE_WRITE_BEGIN);
    if (!out) { answer_error(FL("can't write")); return true; }
    strcpy(put_path, arg);
    strcpy(put_name, FL("file"));
    put_sd = sd;
    put_size = size; put_crc = sum;
    crc = moved = 0;
    ++current;
    show_path(arg);
    Serial.println(FL("@ok"));
  }
  return true;
}

FLASHMEM __attribute__((noinline)) static void handle_line() {
  char *arg = split_line();

  if (!strcmp(line, FL("@hi")) || !strcmp(line, FL("@connect")) || (!strcmp(line, FL("@start")) && !strcmp(arg, mode_name()))) {
    if (state_ == USB_WAIT) state_ = USB_READY;
    say_hi(mode_name());
  } else if (!strcmp(line, FL("@done"))) {
    if (out) return answer_error(FL("file not finished"));
    Serial.println(FL("@ok"));
    finish();
  } else if (files_mode && handle_files(arg)) {
  } else if (!restoring && !files_mode && !strcmp(line, FL("@list"))) {
    if (!collect_settings()) return answer_error(FL("can't prepare"));
    current = 0;
    for (int i = 0; i < count; ++i) {
      File f = fs_of(entries[i].sd).open(entries[i].name);
      if (!f) continue;
      Serial.printf(FL("@file %s %lu\n"), entries[i].name, (unsigned long)f.size());
      f.close();
    }
    Serial.println(FL("@end"));
  } else if (!restoring && !files_mode && !strcmp(line, FL("@get"))) {
    for (int i = 0; i < count; ++i) {
      if (strcmp(entries[i].name, arg)) continue;
      if (in) in.close();
      in = fs_of(entries[i].sd).open(entries[i].name);
      if (!in) break;
      current = i + 1;
      set_text(arg);
      crc = 0;
      return; // send_step() does the rest
    }
    answer_error(FL("can't read"));
  } else if (restoring && !strcmp(line, FL("@put"))) {
    char name[NAME_SIZE];
    unsigned long size = 0, sum = 0;
    if (out) out.close();
    put_name[0] = 0;
    if (sscanf(arg, FL("%19s %lu %lx"), name, &size, &sum) != 3 || !valid_name(name) || !size)
      return answer_error(FL("bad file"));
    if (!open_temp(name)) return answer_error(FL("can't write"));
    strcpy(put_name, name);
    set_text(name);
    put_size = size; put_crc = sum;
    crc = moved = 0;
    ++current;
    Serial.println(FL("@ok"));
  } else if ((restoring || files_mode) && !strcmp(line, FL("@d"))) {
    receive_data(arg);
  } else if ((restoring || files_mode) && !strcmp(line, FL("@end"))) {
    if (!put_name[0]) return answer_error(FL("no file"));
    out.close();
    if (moved != put_size || crc != put_crc) return answer_error(FL("checksum"));
    if (files_mode) { // may be large: check_step() does the rest
      in = fs_of(put_sd).open(TEMP_FILE);
      if (!in) return answer_error(FL("can't write"));
      checking = true;
      moved = crc = 0;
      return;
    }
    if (!commit_temp(put_name)) return answer_error(FL("can't write"));
    put_name[0] = 0;
    Serial.println(FL("@ok"));
  } else if (line[0] == '@') {
    answer_error(files_mode ? FL("module is in Files") : restoring ? FL("module is in Restore") : FL("module is in Backup"));
  }
}

FLASHMEM __attribute__((noinline)) static void handle_call(const char *refused) {
  const char *arg = split_line();
  if (!strcmp(line, FL("@connect"))) {
    say_hi(FL("ready"));
  } else if (!strcmp(line, FL("@start"))) {
    const bool restore = !strcmp(arg, FL("restore")), files = !strcmp(arg, FL("files"));
    if (!restore && !files && strcmp(arg, FL("backup"))) refused = FL("backup, restore or files?");
    else if (state_ != IDLE) refused = FL("Backup is open on the module");
    if (refused) {
      Serial.println();
      return answer_error(refused);
    }
    reset(restore, true);
    files_mode = files;
    remote_ = true;
    heard_ms = millis();
    state_ = USB_READY;
    say_hi(mode_name());
  }
}
FLASHMEM __attribute__((noinline)) bool Listen(char c, const char *refused) {
  static char before = 0;
  if (!in_call) {
    in_call = c == '@' && before == '\n';
    before = c;
    if (!in_call) return false;
    line_len = 0;
  }
  if (c == '\n') {
    in_call = false;
    before = c;
    const bool fits = line_len < sizeof(line);
    line[fits ? line_len : 0] = 0;
    line_len = 0;
    handle_call(refused);
  } else if (c != '\r') {
    if (line_len < sizeof(line) - 1) line[line_len] = c;
    if (line_len < sizeof(line)) ++line_len;
  }
  return true;
}

FLASHMEM __attribute__((noinline)) static void send_step() {
  static const char digits[] = "0123456789abcdef";
  for (int i = 0; i < 4; ++i) {
    if (Serial.availableForWrite() < 64) return; // the computer is slower
    const int n = in.read(buffer, 64);
    if (n <= 0) {
      in.close();
      Serial.printf(FL("@end %08lx\n"), (unsigned long)crc);
      return;
    }
    crc = crc32(crc, buffer, n);
    char hex[64 * 2 + 5] = "@d ";
    char *p = hex + 3;
    for (int k = 0; k < n; ++k) {
      *p++ = digits[buffer[k] >> 4];
      *p++ = digits[buffer[k] & 15];
    }
    *p++ = '\n';
    Serial.write((const uint8_t *)hex, p - hex);
    heard_ms = millis();
  }
}

FLASHMEM __attribute__((noinline)) static void check_step() {
  heard_ms = millis();
  for (int i = 0; i < 16; ++i) {
    const int n = in.read(buffer, CHUNK);
    if (n > 0) {
      crc = crc32(crc, buffer, n);
      moved += n;
      continue;
    }
    in.close();
    checking = false;
    if (moved != put_size || crc != put_crc || !commit_file()) return answer_error(FL("can't write"));
    put_name[0] = 0;
    Serial.println(FL("@ok"));
    return;
  }
}

FLASHMEM __attribute__((noinline)) static void usb_step() {
  if (in) return checking ? check_step() : send_step();
  while (Serial.available() > 0) {
    const char c = Serial.read();
    if (c == '\r') continue;
    if (c != '\n') {
      if (line_len < sizeof(line) - 1) line[line_len] = c;
      if (line_len < sizeof(line)) ++line_len; // too long: size reached
      continue;
    }
    const bool fits = line_len < sizeof(line);
    line[fits ? line_len : 0] = 0;
    line_len = 0;
    if (fits) handle_line();
    else answer_error(FL("line too long"));
    heard_ms = millis();
    return; // one per call
  }
}

FLASHMEM __attribute__((noinline)) static void step() {
  switch (state_) {
    case RUNNING: copy_step(); break;
    case USB_WAIT:
    case USB_READY:
      usb_step();
      // the computer is gone: nobody may be at the module to cancel
      if (remote_ && state_ == USB_READY && millis() - heard_ms > 15000) Stop();
      break;
    case DONE:
      if (restored_any && millis() - done_ms > 1500) restart();
      if (remote_ && millis() - done_ms > 2500) Stop(); // and back to playing
      break;
    default: break;
  }
}
void Poll() {
  if (state_ != IDLE) step();
}

} // namespace Backup
} // namespace OC
