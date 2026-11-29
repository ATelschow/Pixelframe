#pragma region Sampling_and_FFT_stuff
unsigned int sampling_period_us;
byte peak[] = {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0};              // The length of these arrays must be >= NUM_BANDS
int barHeight=0;
int oldBarHeights[] = {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0};
int oldBarHeights1[] = {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0};
int bandValues[] = {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0};
portMUX_TYPE bandValuesMux = portMUX_INITIALIZER_UNLOCKED;   // protects the copy into bandValues (Task1 -> Task2)
// double vReal[SAMPLES];
// double vImag[SAMPLES];
float vReal[samples];
float vImag[samples];

unsigned long newTime;

// arduinoFFT FFT = arduinoFFT(vReal, vImag, SAMPLES, SAMPLING_FREQ);
ArduinoFFT<float> FFT = ArduinoFFT<float>(vReal, vImag, samples, samplingFrequency); /* Create FFT object */
#pragma endregion Sampling_and_FFT_stuff

#pragma region I2s_Mikrofon
// I2S microphone: standard mode, 16 bit, mono (left slot), samplingFrequency
I2SClass mic;
#pragma endregion I2s_Mikrofon