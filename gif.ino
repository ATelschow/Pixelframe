// GIF mode: plays the GIF that Task1 put into the flash cache (see nasgif.h)
void gif()
{
if (gifinit == 0)
   {
   decoder.setScreenClearCallback(screenClearCallback);
   decoder.setUpdateScreenCallback(updateScreenCallback);
   decoder.setDrawPixelCallback(drawPixelCallback);
   decoder.setFileSeekCallback(fileSeekCallback);
   decoder.setFilePositionCallback(filePositionCallback);
   decoder.setFileReadCallback(fileReadCallback);
   decoder.setFileReadBlockCallback(fileReadBlockCallback);
   gifinit = 1;
   }

// Task1 writes flash: pause, keep showing the last frame
if (gifHold)
   {
   gifHoldAck = true;
   delay(5);
   return;
   }

// take over the next GIF (mapped flash, or NULL = nothing)
if (gifNextReady)
   {
   __sync_synchronize();
   gifBuf = gifNextBuf;
   gifLen = gifNextLen;
   gifPos = 0;
   gifNextReady = false;
   matrix->clear();
   if (gifBuf && (decoder.startDecoding() < 0))
      {
      Serial.println("GIF: not a valid GIF file");
      gifBuf = NULL;
      gifLen = 0;
      }
   }

// nothing loaded (yet): dark screen
if (gifBuf == NULL)
   {
   FastLED.clear();
   FastLED.show();
   delay(50);
   return;
   }

decoder.decodeFrame();
}
