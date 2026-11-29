void charge()
{
FastLED.clear();
int batteryheight=0;   
batteryvoltage=0;
for (int i=0;i<10;i++) 
   {
   batteryvoltage = batteryvoltage + (analogReadMilliVolts(32));
   }
   batteryvoltage= batteryvoltage / 5;
   // batteryvoltage_unload = batteryvoltage_unload*1076/1000;
   Serial.print("batteryvoltage: ");
   Serial.println(batteryvoltage);

batteryheight = (batteryvoltage - 2600) /105;
   Serial.print("batteryheight: ");
   Serial.println(batteryheight);

   int colorIndex = (batteryvoltage - 2600) / 7;
   colorIndex = (colorIndex / 32) * 32;
   Serial.print("colorIndex: ");
   Serial.println(colorIndex);


for (int i=0; i<batteryheight;i++)
   {
   matrix->drawPixel(7, ((rows-1)-i), ColorFromPalette(BatteryPal, colorIndex)); 
   matrix->drawPixel(8, ((rows-1)-i), ColorFromPalette(BatteryPal, colorIndex)); 
   // matrix->drawPixel(9, ((rows-1)-i), ColorFromPalette(BatteryPal, colorIndex)); 
   }
FastLED.show();
delay(100);
}