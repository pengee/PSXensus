/* romdb.c - the games on the USB sticks. The unit shows every inserted stick as the folder \UH<number>; the list
 * is what one finds in \UH<number>\PSX\games (the app's own home, one folder deep inside it) and, for anyone who
 * just drops files loose, at the stick top and one folder deep. The PSX folder itself is never descended into -
 * its BIOS .bin files are not games. shell.cpp asks for the list again on every open of the picker.
 *
 * A .bin beside a .cue is left out: the cue says where the tracks are, and a bare .bin is then read with guessed
 * offsets, which breaks the CD audio of most games. A .bin without its cue still makes the list - Mode 1 dumps
 * and homebrew play fine from it alone. */
#include <ihu/ihu.h>
#include "plat.h"

static wchar_t paths[ROM_LIMIT][600];                      /* deep sticks can stack \UHn + a long folder + a long name; wsprintfW does not bound */
static char titles[ROM_LIMIT][96];
static int count;

static void wcopy(wchar_t *d, const wchar_t *s) { while ((*d++ = *s++)) {} }
static void scopy(char *d, const char *s) { while ((*d++ = *s++)) {} }
static int icmp(const char *a, const char *b)
{
  for (;; a++, b++) {
    int x = *a >= 'A' && *a <= 'Z' ? *a + 32 : *a, y = *b >= 'A' && *b <= 'Z' ? *b + 32 : *b;
    if (x != y) return x - y;
    if (!x) return 0;
  }
}

static const wchar_t *psx_extension(const wchar_t *name)   /* .cue, .bin, .pbp, upper or lower; 0 or the dot */
{
  const wchar_t *dot = 0, *s;
  wchar_t a, b, c;
  for (s = name; *s; s++) if (*s == L'.') dot = s;
  if (!dot || !dot[1] || !dot[2] || !dot[3] || dot[4]) return 0;
  a = dot[1] >= L'A' && dot[1] <= L'Z' ? dot[1] + 32 : dot[1];
  b = dot[2] >= L'A' && dot[2] <= L'Z' ? dot[2] + 32 : dot[2];
  c = dot[3] >= L'A' && dot[3] <= L'Z' ? dot[3] + 32 : dot[3];
  if (a == L'c' && b == L'u' && c == L'e') return dot;
  if (a == L'b' && b == L'i' && c == L'n') return dot;
  if (a == L'p' && b == L'b' && c == L'p') return dot;
  return 0;
}

static int add(const wchar_t *path)
{
  const wchar_t *base = path, *s, *dot;
  size_t n;
  if (count >= ROM_LIMIT) return 0;
  for (s = path; *s; s++) if (*s == L'\\') base = s + 1;
  wcopy(paths[count], path);
  for (n = 0; base[n] && n < sizeof titles[0] - 5; n++) titles[count][n] = (char)base[n];
  titles[count][n] = 0;
  dot = psx_extension(base);
  if (dot && dot - base < n) titles[count][dot - base] = 0;   /* the extension, as far as the title kept it */
  count++;
  return 1;
}

static int has_cue(const wchar_t *bin_path)                /* the same place, the same name, a .cue instead */
{
  wchar_t cue[600];
  const wchar_t *dot;
  size_t n;
  dot = psx_extension(bin_path);
  if (!dot || (dot[1] != L'b' && dot[1] != L'B')) return 0; /* only .bin can have a cue; the check is cheap anyway */
  n = dot - bin_path;
  if (n > sizeof cue - 6) return 0;
  for (size_t i = 0; i < n; i++) cue[i] = bin_path[i];
  cue[n] = L'.'; cue[n + 1] = L'c'; cue[n + 2] = L'u'; cue[n + 3] = L'e'; cue[n + 4] = 0;
  return GetFileAttributesW(cue) != INVALID_FILE_ATTRIBUTES;
}

static int wicmp(const wchar_t *a, const wchar_t *b)
{
  for (;; a++, b++) {
    wchar_t x = *a >= L'A' && *a <= L'Z' ? *a + 32 : *a, y = *b >= L'A' && *b <= L'Z' ? *b + 32 : *b;
    if (x != y) return x - y;
    if (!x) return 0;
  }
}

static int is_psx_folder(const wchar_t *name)             /* our own root: its BIOS .bin is not a game */
{
  return wicmp(name, L"PSX") == 0;
}

int psx_root(wchar_t *out, int n)
{
  WIN32_FIND_DATAW fd;
  HANDLE h;
  int found = 0;
  h = FindFirstFileW(L"\\UH*", &fd);
  if (h == INVALID_HANDLE_VALUE) return 0;
  do {
    wchar_t probe[600];
    if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) continue;
    wsprintfW(probe, L"\\%s\\PSX", fd.cFileName);         /* FAT lookups ignore case: psx, Psx, PSX all hit */
    if (GetFileAttributesW(probe) != INVALID_FILE_ATTRIBUTES) {
      if (out && n > 0) {
        int i = 0;
        while (probe[i] && i < n - 1) { out[i] = probe[i]; i++; }
        out[i] = 0;
      }
      found = 1;
      break;
    }
  } while (FindNextFileW(h, &fd));
  FindClose(h);
  return found;
}

static void scan_folder(const wchar_t *folder, int depth)
{
  wchar_t pattern[604];
  WIN32_FIND_DATAW fd;
  HANDLE h;
  wsprintfW(pattern, L"%s\\*", folder);
  h = FindFirstFileW(pattern, &fd);
  if (h == INVALID_HANDLE_VALUE) return;
  do {
    if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
      if (psx_extension(fd.cFileName)) {
        wchar_t full[600];
        wsprintfW(full, L"%s\\%s", folder, fd.cFileName);
        add(full);
      }
    } else if (depth < 1 && fd.cFileName[0] != L'.' && !(depth == 0 && is_psx_folder(fd.cFileName))) {
      wchar_t sub[600];
      wsprintfW(sub, L"%s\\%s", folder, fd.cFileName);
      scan_folder(sub, depth + 1);
    }
  } while (count < ROM_LIMIT && FindNextFileW(h, &fd));
  FindClose(h);
}

int romdb_scan(void)
{
  WIN32_FIND_DATAW fd;
  HANDLE h;
  int i, j;
  count = 0;
  h = FindFirstFileW(L"\\UH*", &fd);
  if (h == INVALID_HANDLE_VALUE) return 0;
  do
    if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
      wchar_t root[600];
      wsprintfW(root, L"\\%s", fd.cFileName);
      scan_folder(root, 0);
      {                                                    /* the app's own root: games live in PSX\games */
        wchar_t games[600];
        wsprintfW(games, L"%s\\PSX\\games", root);
        scan_folder(games, 0);
      }
    }
  while (count < ROM_LIMIT && FindNextFileW(h, &fd));
  FindClose(h);
  {                                                        /* the .bin that a .cue already speaks for goes back out */
    for (i = 0; i < count; i++)
      if (has_cue(paths[i])) {
        for (j = i; j + 1 < count; j++) {
          wcopy(paths[j], paths[j + 1]);
          scopy(titles[j], titles[j + 1]);
        }
        count--;
        i--;
      }
  }
  {                                                        /* a short list, by title, so it reads like one */
    for (i = 1; i < count; i++) {
      wchar_t p[600];
      char t[96];
      wcopy(p, paths[i]);
      scopy(t, titles[i]);
      for (j = i; j > 0 && icmp(titles[j - 1], t) > 0; j--) {
        wcopy(paths[j], paths[j - 1]);
        scopy(titles[j], titles[j - 1]);
      }
      wcopy(paths[j], p);
      scopy(titles[j], t);
    }
  }
  return count;
}

const wchar_t *romdb_path(int i) { return i >= 0 && i < count ? paths[i] : 0; }
const char *romdb_title(int i) { return i >= 0 && i < count ? titles[i] : 0; }
