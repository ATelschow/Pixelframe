#pragma region gif


const uint16_t MATRIX_WIDTH  = kMatrixWidth;
const uint16_t MATRIX_HEIGHT = kMatrixHeight;
const uint16_t mw = MATRIX_WIDTH;
const uint16_t mh = MATRIX_HEIGHT;
const uint32_t NUMMATRIX = mw*mh;
const uint32_t NUM_LEDS = NUMMATRIX;
float matrix_gamma = 1; // higher number is darker, needed for Neomatrix more than SmartMatrix

void show_free_mem(const char *pre=NULL) {
    Framebuffer_GFX::show_free_mem(pre);
}

void die(const char *mesg) {
    Serial.println(mesg);
    while(1) delay((uint32_t)1); // while 1 loop only triggers watchdog on ESP chips
}

void *mallocordie(const char *varname, uint32_t req, bool psram=true) {
    // If varname starts with @, show debug for the allocation
    void *mem;

#ifndef BOARD_HAS_PSRAM
    psram = false;
#endif
    if (varname[0] == '@') {
        if (psram) Serial.print("PS");
        Serial.print("Malloc ");
        Serial.print(varname);
        Serial.print(" . Requested bytes: ");
        Serial.println(req);
    }
#ifdef ESP32
    if (psram) {
        mem = ps_malloc(req);
    } else {
        mem = malloc(req);
    }
#else
    mem = malloc(req);
#endif

    if (mem) {
        return mem;
    } else {
        show_free_mem();
        Serial.println("vvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvv");
        Serial.print("FATAL: ");
        if (psram) Serial.print("ps_");
        Serial.print("malloc failed for ");
        Serial.print(varname);
        Serial.print(" . Requested bytes: ");
        Serial.println(req);
        Serial.println("^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^");
        while (1); // delay(1);  Adding this seems to cause an ESP32 bug
    }
    return NULL;
}
uint32_t millisdiff(uint32_t before) {
    return((millis()-before) ? (millis()-before): 1);
}

#include "GifDecoder.h"
#include "Arduino.h"


// If the matrix is a different size than the GIFs, allow panning through the GIF
// while displaying it, or bouncing it around if it's smaller than the display
int OFFSETX = 0;
int OFFSETY = 0;
int FACTX = 0;
int FACTY = 0;

const char *pathname = "/explode2.gif";
char *pathname1 = "/no2.gif";


/* template parameters are maxGifWidth, maxGifHeight, lzwMaxBits
 * 
 * The lzwMaxBits value of 12 supports all GIFs, but uses 16kB RAM
 * lzwMaxBits can be set to 10 or 11 for small displays, 12 for large displays
 * All 32x32-pixel GIFs tested work with 11, most work with 10
 */
GifDecoder<kMatrixWidth, kMatrixHeight, 12> decoder;

// decoder reads from the GIF in mapped flash (gifBuf/gifLen/gifPos, see nasgif.h)
bool fileSeekCallback(unsigned long position) { if (position > gifLen) return false; gifPos = position; return true; }
unsigned long filePositionCallback(void) { return gifPos; }
int fileReadCallback(void) { return (gifPos < gifLen) ? gifBuf[gifPos++] : -1; }
int fileReadBlockCallback(void * buffer, int numberOfBytes)
   {
   int n = min((int)(gifLen - gifPos), numberOfBytes);
   if (n <= 0) return -1;
   memcpy(buffer, gifBuf + gifPos, n);
   gifPos += n;
   return n;
   }



#pragma endregion gif