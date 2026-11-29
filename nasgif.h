#pragma region nasgif
// GIFs from NAS via FTP, cached in flash.
// Credentials in inserts.h (inside #if defined(nas_ftp)): ftp_ip, ftp_user, ftp_password
//
// Task1 (core 0, gifService()): lists the NAS folder, downloads a GIF once into the flash
//   partition "gifcache" (see partitions.csv). The whole partition is mapped into the address
//   space once at boot (one mmap, never unmapped: several mappings of the same 64KB flash page
//   share one address and unmapping one of them would invalidate the others).
// Task2 (core 1, gif()): decodes directly from the mapped flash -> no RAM needed for GIFs.
// The flash cache is only a copy: the NAS stays the source. "Liste neu laden" in the web UI
// forgets the cache, GIFs are written again on next use. Within one boot each GIF is written once.
// The webserver reads the list / sets the selection (gifJson(), gifSelected).

#include <vector>
#include <algorithm>
#include <esp_partition.h>

#define GIF_FTP_DIR        "/gifs"        // path as seen by the FTP server (FTP root = NAS disk)
#define GIF_MAX_BYTES      (512 * 1024)   // larger files are skipped
#define GIF_CYCLE_MS       10000          // "all" mode: time per GIF
#define GIF_RETRY_MS       10000          // retry listing after FTP error
#define GIF_MAX_FILES      200
#define GIF_CACHE_SUBTYPE  0x40           // partitions.csv: gifcache, data, 0x40
#define GIF_SECTOR         4096           // flash erase size

// current GIF, only used by Task2 / decoder callbacks
const uint8_t *gifBuf = NULL;
size_t gifLen = 0;
size_t gifPos = 0;

// next GIF, handed over from Task1 to Task2 (gifBuf == NULL -> show nothing)
const uint8_t *gifNextBuf = NULL;
size_t gifNextLen = 0;
volatile bool gifNextReady = false;

// Task1 asks Task2 to pause decoding while flash is written
volatile bool gifHold = false;
volatile bool gifHoldAck = false;

// flash cache, only used by Task1
struct GifCacheEntry
   {
   String name;
   uint32_t off;
   uint32_t len;
   };
const esp_partition_t *gifPart = NULL;
const uint8_t *gifCacheBase = NULL;   // whole gifcache partition, mapped once
std::vector<GifCacheEntry> gifCache;
uint32_t gifCacheNext = 0;
uint8_t gifStage[GIF_SECTOR];   // download buffer (one flash sector)

// list and state, shared with webserver -> gifMutex
SemaphoreHandle_t gifMutex = NULL;
std::vector<String> gifFiles;
String gifStatus = "noch nicht geladen";
volatile int  gifListState = 0;        // 0 = not loaded, 1 = ok, -1 = error
volatile bool gifListRefresh = true;   // set by webserver -> reload list (and forget cache)
volatile int  gifSelected = -1;        // -1 = all (cycle), >= 0 = index in gifFiles
volatile bool gifSelectChanged = true; // set by webserver -> load selection
volatile bool gifPaused = false;       // true = stay on current GIF (no cycling)
volatile int  gifStep = 0;             // set by webserver: +1 next, -1 previous
volatile int  gifCurrent = -1;         // index of last loaded GIF
unsigned long gifLastLoad = 0;
unsigned long gifLastError = 0;

void gifInit()
{
gifMutex = xSemaphoreCreateMutex();
gifPart = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, (esp_partition_subtype_t)GIF_CACHE_SUBTYPE, "gifcache");
if (gifPart)
   {
   const void *p = NULL;
   esp_partition_mmap_handle_t h;
   if (esp_partition_mmap(gifPart, 0, gifPart->size, ESP_PARTITION_MMAP_DATA, &p, &h) == ESP_OK)
      {
      gifCacheBase = (const uint8_t *)p;
      Serial.printf("GIF: cache partition %u KB\n", (unsigned)(gifPart->size / 1024));
      }
   else
      {
      gifPart = NULL;
      Serial.println("GIF: mmap of gifcache failed");
      }
   }
else Serial.println("GIF: no gifcache partition (partitions.csv missing?)");
}

void gifSetStatus(const String &s)
{
xSemaphoreTake(gifMutex, portMAX_DELAY);
gifStatus = s;
xSemaphoreGive(gifMutex);
Serial.println("GIF: " + s);
}


// ---------- minimal FTP client (passive mode, binary) ----------
class MiniFtp
{
public:
   WiFiClient ctrl;
   String lastReply;

   // read one (possibly multi-line) reply, return the 3-digit code or -1
   int readReply(uint32_t timeout_ms = 5000)
      {
      uint32_t start = millis();
      String line;
      int code = -1;
      while (millis() - start < timeout_ms)
         {
         while (ctrl.available())
            {
            char c = ctrl.read();
            if (c != '\n')
               {
               line += c;
               continue;
               }
            line.trim();
            if (line.length() >= 3 && isdigit(line[0]) && isdigit(line[1]) && isdigit(line[2]))
               {
               int lc = line.substring(0, 3).toInt();
               if (code < 0) code = lc;
               if (lc == code && (line.length() == 3 || line[3] == ' '))
                  {
                  lastReply = line;
                  return code;
                  }
               }
            line = "";
            }
         if (!ctrl.connected()) break;
         delay(2);
         }
      lastReply = "keine Antwort vom NAS";
      return -1;
      }

   int cmd(const String &c, uint32_t timeout_ms = 5000)
      {
      ctrl.print(c + "\r\n");
      return readReply(timeout_ms);
      }

   bool open()
      {
      ctrl.stop();
      if (!ctrl.connect(ftp_ip, 21, 3000))
         {
         lastReply = "NAS nicht erreichbar";
         return false;
         }
      if (readReply() != 220) return false;
      int r = cmd(String("USER ") + ftp_user);
      if (r == 331) r = cmd(String("PASS ") + ftp_password);
      if (r != 230) return false;
      return cmd("TYPE I") == 200;
      }

   void close()
      {
      if (ctrl.connected()) cmd("QUIT", 1000);
      ctrl.stop();
      }

   // PASV -> "227 Entering Passive Mode (h1,h2,h3,h4,p1,p2)"
   bool pasv(WiFiClient &data)
      {
      if (cmd("PASV") != 227) return false;
      int a = lastReply.indexOf('(');
      int b = lastReply.indexOf(')', a);
      if (a < 0 || b < 0) return false;
      String s = lastReply.substring(a + 1, b);
      int v[6];
      for (int i = 0; i < 6; i++)
         {
         int k = s.indexOf(',');
         v[i] = (k < 0 ? s : s.substring(0, k)).toInt();
         s = (k < 0) ? "" : s.substring(k + 1);
         }
      IPAddress ip(v[0], v[1], v[2], v[3]);
      return data.connect(ip, v[4] * 256 + v[5], 3000);
      }

   // file names in current dir (NLST: names only, independent of server listing format)
   bool nlst(std::vector<String> &out)
      {
      WiFiClient data;
      if (!pasv(data)) return false;
      int r = cmd("NLST");
      if (r != 150 && r != 125)
         {
         data.stop();
         return false;
         }
      String line;
      uint32_t start = millis();
      while ((data.connected() || data.available()) && (millis() - start < 10000))
         {
         while (data.available())
            {
            char c = data.read();
            if (c == '\n')
               {
               line.trim();
               if (line.length()) out.push_back(line);
               line = "";
               }
            else line += c;
            }
         delay(2);
         }
      line.trim();
      if (line.length()) out.push_back(line);
      data.stop();
      int e = readReply();
      return (e == 226 || e == 250);
      }

   // file size via SIZE, 0 if unknown
   uint32_t size(const String &path)
      {
      if (cmd("SIZE " + path) != 213) return 0;
      return lastReply.substring(4).toInt();
      }

   // download file into flash partition at off (range must be erased), exactly expect bytes
   bool retrToFlash(const String &path, const esp_partition_t *part, uint32_t off, uint32_t expect)
      {
      WiFiClient data;
      if (!pasv(data)) return false;
      int r = cmd("RETR " + path);
      if (r != 150 && r != 125)
         {
         data.stop();
         return false;
         }
      uint32_t len = 0;    // bytes written to flash
      uint32_t fill = 0;   // bytes in gifStage
      uint32_t start = millis();
      bool ok = true;
      while ((data.connected() || data.available()) && (millis() - start < 20000))
         {
         int n = data.available();
         if (n <= 0)
            {
            delay(2);
            continue;
            }
         n = data.read(gifStage + fill, min((uint32_t)n, (uint32_t)(GIF_SECTOR - fill)));
         if (n <= 0) continue;
         fill += n;
         if (len + fill > expect)
            {
            ok = false;
            lastReply = "Datei groesser als angegeben";
            break;
            }
         if (fill == GIF_SECTOR)
            {
            if (esp_partition_write(part, off + len, gifStage, fill) != ESP_OK)
               {
               ok = false;
               lastReply = "Flash Schreibfehler";
               break;
               }
            len += fill;
            fill = 0;
            }
         }
      if (ok && fill)
         {
         if (esp_partition_write(part, off + len, gifStage, fill) != ESP_OK)
            {
            ok = false;
            lastReply = "Flash Schreibfehler";
            }
         else len += fill;
         }
      data.stop();
      int e = readReply();
      if (ok && (e != 226) && (e != 250)) ok = false;
      if (ok && (len != expect))
         {
         ok = false;
         lastReply = "unvollstaendig (" + String(len) + " von " + String(expect) + " Bytes)";
         }
      return ok;
      }
};


// ---------- Task1 side ----------
void gifLoadList()
{
MiniFtp ftp;
std::vector<String> names;
bool ok = ftp.open();
if (ok && (ftp.cmd(String("CWD ") + GIF_FTP_DIR) != 250))
   {
   ftp.lastReply = String("Ordner ") + GIF_FTP_DIR + " nicht gefunden (" + ftp.lastReply + ")";
   ok = false;
   }
if (ok) ok = ftp.nlst(names);
String err = ftp.lastReply;
ftp.close();

std::vector<String> gifs;
for (auto &n : names)
   {
   String base = n.substring(n.lastIndexOf('/') + 1);
   String lower = base;
   lower.toLowerCase();
   if (lower.endsWith(".gif")) gifs.push_back(base);
   }
std::sort(gifs.begin(), gifs.end(), [](const String &a, const String &b) { return a.compareTo(b) < 0; });
if (gifs.size() > GIF_MAX_FILES) gifs.resize(GIF_MAX_FILES);

xSemaphoreTake(gifMutex, portMAX_DELAY);
if (ok)
   {
   gifFiles = gifs;
   gifStatus = String(gifFiles.size()) + " GIFs in " + GIF_FTP_DIR;
   gifListState = 1;
   }
else
   {
   gifStatus = "NAS Fehler: " + err;
   gifListState = -1;
   }
String s = gifStatus;
xSemaphoreGive(gifMutex);
Serial.println("GIF: " + s);

if (ok)   // NAS content may have changed -> forget cache (flash is rewritten on next use)
   {
   gifCache.clear();
   gifCacheNext = 0;
   }
}

// hand a GIF (or NULL = nothing) over to Task2
void gifHandOver(const uint8_t *p, size_t len)
{
gifNextBuf = p;
gifNextLen = len;
__sync_synchronize();   // data visible before the flag
gifNextReady = true;
}

// pause Task2 decoding (it keeps showing the last frame) before flash is written
void gifHoldTask2()
{
gifHoldAck = false;
gifHold = true;
uint32_t start = millis();
while (!gifHoldAck && (GPIO5 == 7) && (millis() - start < 3000)) delay(5);
}

static uint32_t gifAlign(uint32_t n) { return (n + GIF_SECTOR - 1) & ~(uint32_t)(GIF_SECTOR - 1); }

bool gifLoadFile(int idx)
{
String name;
xSemaphoreTake(gifMutex, portMAX_DELAY);
if (idx >= 0 && idx < (int)gifFiles.size()) name = gifFiles[idx];
xSemaphoreGive(gifMutex);
if (name.length() == 0) return false;
gifCurrent = idx;

if (!gifPart)
   {
   gifSetStatus("kein GIF-Cache im Flash (partitions.csv fehlt?)");
   return false;
   }

int ci = -1;
for (size_t i = 0; i < gifCache.size(); i++)
   if (gifCache[i].name == name) ci = i;

uint32_t off, len;
bool fromNas = (ci < 0);
if (fromNas)
   {
   MiniFtp ftp;
   String path = String(GIF_FTP_DIR) + "/" + name;
   if (!ftp.open())
      {
      gifSetStatus(name + ": " + ftp.lastReply);
      return false;
      }
   len = ftp.size(path);
   if ((len == 0) || (len > GIF_MAX_BYTES) || (len > gifPart->size))
      {
      ftp.close();
      gifSetStatus(name + ": " + ((len == 0) ? String("Groesse unbekannt") : "zu gross (" + String(len / 1024) + " KB)"));
      return false;
      }
   uint32_t need = gifAlign(len);
   if (gifCacheNext + need > gifPart->size)   // cache full -> start over at the beginning
      {
      gifCache.clear();
      gifCacheNext = 0;
      }
   off = gifCacheNext;
   gifCache.erase(std::remove_if(gifCache.begin(), gifCache.end(), [&](const GifCacheEntry &e)
      { return (e.off < off + need) && (off < e.off + gifAlign(e.len)); }), gifCache.end());

   gifSetStatus(name + " wird vom NAS geladen ...");
   gifHoldTask2();
   bool ok = (esp_partition_erase_range(gifPart, off, need) == ESP_OK);
   if (!ok) ftp.lastReply = "Flash Loeschfehler";
   if (ok) ok = ftp.retrToFlash(path, gifPart, off, len);
   String err = ftp.lastReply;
   ftp.close();
   if (!ok)
      {
      gifHandOver(NULL, 0);   // flash may have overwritten the current GIF -> show nothing
      gifHold = false;
      gifSetStatus(name + ": " + err);
      return false;
      }
   gifCacheNext = off + need;
   gifCache.push_back({name, off, len});
   }
else
   {
   off = gifCache[ci].off;
   len = gifCache[ci].len;
   }

gifHandOver(gifCacheBase + off, len);
gifHold = false;
gifSetStatus(name + " (" + String(len / 1024.0, 1) + " KB, " + (fromNas ? "vom NAS" : "aus Cache") + ")");
return true;
}

// called by Task1 while program 7 (GIF) is active
void gifService()
{
unsigned long now = millis();

if (gifListRefresh || (gifListState == 0) || ((gifListState < 0) && (now - gifLastError > GIF_RETRY_MS)))
   {
   gifListRefresh = false;
   gifLoadList();
   if (gifListState < 0)
      {
      gifLastError = now;
      return;
      }
   gifSelectChanged = true;
   }

if ((gifListState != 1) || gifFiles.empty() || gifNextReady) return;

int n = (int)gifFiles.size();
int want = -2;
if (gifStep != 0)
   {
   int step = gifStep;
   gifStep = 0;
   gifSelectChanged = false;
   if (gifCurrent < 0) want = (step > 0) ? 0 : n - 1;
   else want = ((gifCurrent + step) % n + n) % n;
   if (gifSelected >= 0) gifSelected = want;   // single mode: selection follows
   }
else if (gifSelectChanged)
   {
   gifSelectChanged = false;
   want = (gifSelected >= 0) ? gifSelected : (gifCurrent + 1);
   }
else if ((gifSelected < 0) && !gifPaused && (now - gifLastLoad >= GIF_CYCLE_MS))
   {
   want = gifCurrent + 1;
   }
if (want == -2) return;
if ((want < 0) || (want >= n)) want = 0;

gifLastLoad = now;
gifLoadFile(want);
}


// ---------- webserver side ----------
String jsonEscape(const String &s)
{
String o;
for (unsigned int i = 0; i < s.length(); i++)
   {
   char c = s[i];
   if (c == '"' || c == '\\') { o += '\\'; o += c; }
   else if ((uint8_t)c < 0x20) o += ' ';
   else o += c;
   }
return o;
}

String gifJson()
{
if (xSemaphoreTake(gifMutex, pdMS_TO_TICKS(200)) != pdTRUE)
   return "{\"state\":0,\"selected\":-1,\"current\":-1,\"status\":\"busy\",\"files\":[]}";
String s = "{\"state\":" + String((int)gifListState)
         + ",\"selected\":" + String((int)gifSelected)
         + ",\"current\":" + String((int)gifCurrent)
         + ",\"paused\":" + String(gifPaused ? 1 : 0)
         + ",\"status\":\"" + jsonEscape(gifStatus) + "\",\"files\":[";
for (size_t i = 0; i < gifFiles.size(); i++)
   {
   if (i) s += ',';
   s += "\"" + jsonEscape(gifFiles[i]) + "\"";
   }
s += "]}";
xSemaphoreGive(gifMutex);
return s;
}
#pragma endregion nasgif
