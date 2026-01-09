// Send a bass drum (MIDI note 36) every 5 seconds over serial.
// Use a Serial→MIDI bridge on the computer (Hairless, SerialMIDI, etc).

const byte MIDI_CHANNEL = 9;            // Channel 10 in MIDI (0-based)
// Core GM Drum Notes (Channel 10)

// Kick
const byte NOTE_BASS           = 36;

// Snare / rim
const byte NOTE_SNARE          = 38;
const byte NOTE_SIDE_STICK     = 37;  // rimshot / stick hit

// Hi-Hats
const byte NOTE_CLOSED_HH      = 42;
const byte NOTE_HH_PEDAL       = 44;
const byte NOTE_OPEN_HH        = 46;

// Toms
const byte NOTE_FLOOR_TOM_LOW  = 41;
const byte NOTE_LOW_TOM        = 45;
const byte NOTE_MID_TOM        = 47;
const byte NOTE_HIGH_TOM       = 50;

// Cymbals
const byte NOTE_CRASH          = 49;
const byte NOTE_RIDE           = 51;
const byte NOTE_RIDE_BELL      = 53;
const byte NOTE_CRASH_2        = 57;

// Wood & percussion
const byte NOTE_WOOD_BLOCK_LOW = 76;
const byte NOTE_WOOD_BLOCK_HI  = 77;

// ─── Hit Detection Configuration ───────────────────────────────────────────
const float THRESHOLD_MULTIPLIER = 3.0;  // Hit must exceed noise floor × this
const int   MIN_THRESHOLD        = 15;   // Absolute minimum threshold
const int   SCAN_TIME_MS         = 10;   // Time to scan for peak after trigger
const int   RETRIGGER_MS         = 40;   // Minimum time between hits (debounce)
const byte  VELOCITY_MIN         = 20;   // Minimum MIDI velocity (soft hit)
const byte  VELOCITY_MAX         = 127;  // Maximum MIDI velocity (hard hit)
const int   SENSOR_MAX           = 700;  // Expected max sensor reading (adjust per piezo)

// ─── Per-Pad State ─────────────────────────────────────────────────────────
int  snareNoiseFloor       = 0;
unsigned long snareLastHit = 0;
bool snareNoteActive       = false;

void sendMidi3(byte status, byte data1, byte data2) {
  Serial.write(status);
  Serial.write(data1);
  Serial.write(data2);
}

void sendNoteOn(byte channel, byte note, byte velocity) {
  byte status = 0x90 | (channel & 0x0F); // Note On, given channel
  sendMidi3(status, note, velocity);
}

void sendNoteOff(byte channel, byte note, byte velocity) {
  byte status = 0x80 | (channel & 0x0F); // Note Off, given channel
  sendMidi3(status, note, velocity);
}

// Map sensor reading to MIDI velocity (1-127)
byte sensorToVelocity(int sensorValue) {
  int clamped = constrain(sensorValue, MIN_THRESHOLD, SENSOR_MAX);
  int velocity = map(clamped, MIN_THRESHOLD, SENSOR_MAX, VELOCITY_MIN, VELOCITY_MAX);
  return (byte)constrain(velocity, 1, 127);
}

// Scan for peak value over SCAN_TIME_MS to capture the true hit strength
int scanForPeak(int pin, int initialValue) {
  int peak = initialValue;
  unsigned long scanStart = millis();
  
  while (millis() - scanStart < SCAN_TIME_MS) {
    int reading = analogRead(pin);
    if (reading > peak) {
      peak = reading;
    }
  }
  return peak;
}

// Calibrate noise floor by sampling when idle
void calibrateNoiseFloor() {
  long sum = 0;
  const int samples = 50;
  
  for (int i = 0; i < samples; i++) {
    sum += analogRead(A0);
    delay(2);
  }
  snareNoiseFloor = (sum / samples) + 2;  // Add small margin
}

void setup() {
  // Hairless likes 115200 by default – match this in the bridge app
  Serial.begin(115200);
  
  // Calibrate noise floor at startup (keep pads still!)
  delay(100);
  calibrateNoiseFloor();
}

void loop() {
  unsigned long now = millis();
  int snareSensor = analogRead(A0);
  
  // Calculate dynamic threshold based on noise floor
  int threshold = max((int)(snareNoiseFloor * THRESHOLD_MULTIPLIER), MIN_THRESHOLD);
  
  // ─── Hit Detection with Peak Scanning ───────────────────────────────────
  if (!snareNoteActive && snareSensor > threshold) {
    // Check retrigger timing (debounce)
    if (now - snareLastHit > RETRIGGER_MS) {
      // Scan for the actual peak of the hit
      int peak = scanForPeak(A0, snareSensor);
      
      // Convert peak to velocity (harder hit = higher velocity)
      byte velocity = sensorToVelocity(peak);
      
      sendNoteOn(MIDI_CHANNEL, NOTE_SNARE, velocity);
      snareNoteActive = true;
      snareLastHit = now;
    }
  }
  
  // ─── Note Off after signal settles ──────────────────────────────────────
  if (snareNoteActive && snareSensor <= snareNoiseFloor + 5) {
    sendNoteOff(MIDI_CHANNEL, NOTE_SNARE, 0);
    snareNoteActive = false;
  }
  
  // Small delay to avoid overwhelming the serial port
  delay(1);
}
