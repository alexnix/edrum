// Send MIDI drum notes based on piezo sensor hits.
// Use a Serial→MIDI bridge on the computer (Hairless, SerialMIDI, etc).

const byte MIDI_CHANNEL = 9;            // Channel 10 in MIDI (0-based)

// ─── GM Drum Note Definitions ──────────────────────────────────────────────
// Kick
const byte NOTE_BASS           = 36;
// Snare / rim
const byte NOTE_SNARE          = 38;
const byte NOTE_SIDE_STICK     = 37;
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

// ─── Drum Pad Structure ────────────────────────────────────────────────────
struct DrumPad {
  byte pin;              // Analog pin (A0, A1, etc.)
  byte note;             // MIDI note number
  int  noiseFloor;       // Calibrated noise floor
  unsigned long lastHit; // Timestamp of last hit
  bool noteActive;       // Is note currently on?
  byte activeNote;       // Note sent on NoteOn, used to match NoteOff
};

// ─── Digital Button Structure ──────────────────────────────────────────────
struct DigitalButton {
  byte pin;              // Digital pin number
  byte note;             // MIDI note number
  bool lastState;        // Last stable state (HIGH = released, LOW = pressed)
  bool noteActive;       // Is note currently on?
  unsigned long lastDebounceTime; // Last time the input changed
};

const unsigned long DEBOUNCE_DELAY_MS = 20;  // Debounce time for digital inputs

bool hiHatOpen = true;  // Tracks pedal state: true = open (pedal up), false = closed (pedal down)

// ═══════════════════════════════════════════════════════════════════════════
// ██  PAD CONFIGURATION - Add your pads here!  ██████████████████████████████
// ═══════════════════════════════════════════════════════════════════════════
// Format: { analogPin, midiNote, 0, 0, false }
DrumPad pads[] = {
  { A0, NOTE_SNARE,     0, 0, false, 0 },
  { A1, NOTE_CLOSED_HH, 0, 0, false, 0 },
  // { A2, NOTE_CLOSED_HH, 0, 0, false, 0 },
  // { A3, NOTE_CRASH,     0, 0, false, 0 },
  // { A4, NOTE_HIGH_TOM,  0, 0, false, 0 },
  // { A5, NOTE_RIDE,      0, 0, false, 0 },
};

const int NUM_PADS = sizeof(pads) / sizeof(pads[0]);

// ═══════════════════════════════════════════════════════════════════════════
// ██  DIGITAL BUTTON CONFIGURATION  █████████████████████████████████████████
// ═══════════════════════════════════════════════════════════════════════════
// Format: { digitalPin, midiNote, HIGH, false, 0 }
DigitalButton buttons[] = {
  { 2, NOTE_HH_PEDAL, HIGH, false, 0 },  // Hi-hat pedal
  { 3, NOTE_BASS,     HIGH, false, 0 },  // Bass drum
};

const int NUM_BUTTONS = sizeof(buttons) / sizeof(buttons[0]);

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
int scanForPeak(byte pin, int initialValue) {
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

// Calibrate noise floor for all pads by sampling when idle
void calibrateNoiseFloors() {
  const int samples = 50;
  
  for (int p = 0; p < NUM_PADS; p++) {
    long sum = 0;
    for (int i = 0; i < samples; i++) {
      sum += analogRead(pads[p].pin);
      delay(2);
    }
    pads[p].noiseFloor = (sum / samples) + 2;  // Add small margin
  }
}

// Process a single digital button with debouncing
void processButton(DigitalButton &btn) {
  unsigned long now = millis();
  bool reading = digitalRead(btn.pin);
  
  // Reset debounce timer if input changed
  if (reading != btn.lastState) {
    btn.lastDebounceTime = now;
  }
  
  // Only act if signal has been stable for debounce period
  if ((now - btn.lastDebounceTime) > DEBOUNCE_DELAY_MS) {
    // Button pressed (LOW because INPUT_PULLUP)
    if (reading == LOW && !btn.noteActive) {
      sendNoteOn(MIDI_CHANNEL, btn.note, 100);  // Fixed velocity for buttons
      btn.noteActive = true;
    }
    // Button released
    else if (reading == HIGH && btn.noteActive) {
      sendNoteOff(MIDI_CHANNEL, btn.note, 0);
      btn.noteActive = false;
    }
  }
  
  btn.lastState = reading;
}

// Process a single drum pad
void processPad(DrumPad &pad) {
  unsigned long now = millis();
  int sensorValue = analogRead(pad.pin);

  // Resolve the actual note to send (hi-hat pad switches between open/closed based on pedal)
  byte note = pad.note;
  if (note == NOTE_CLOSED_HH) {
    note = hiHatOpen ? NOTE_OPEN_HH : NOTE_CLOSED_HH;
  }

  // Calculate dynamic threshold based on noise floor
  int threshold = max((int)(pad.noiseFloor * THRESHOLD_MULTIPLIER), MIN_THRESHOLD);

  // ─── Hit Detection with Peak Scanning ───────────────────────────────────
  if (!pad.noteActive && sensorValue > threshold) {
    // Check retrigger timing (debounce)
    if (now - pad.lastHit > RETRIGGER_MS) {
      // Scan for the actual peak of the hit
      int peak = scanForPeak(pad.pin, sensorValue);

      // Convert peak to velocity (harder hit = higher velocity)
      byte velocity = sensorToVelocity(peak);

      sendNoteOn(MIDI_CHANNEL, note, velocity);
      pad.activeNote = note;
      pad.noteActive = true;
      pad.lastHit = now;
    }
  }

  // ─── Note Off after signal settles ──────────────────────────────────────
  if (pad.noteActive && sensorValue <= pad.noiseFloor + 5) {
    sendNoteOff(MIDI_CHANNEL, pad.activeNote, 0);
    pad.noteActive = false;
  }
}

void setup() {
  pinMode(2, INPUT_PULLUP);
  pinMode(3, INPUT_PULLUP);

  // Hairless likes 115200 by default – match this in the bridge app
  Serial.begin(115200);
  
  // Calibrate noise floor for all pads at startup (keep pads still!)
  delay(100);
  calibrateNoiseFloors();
}

void loop() {
  // Process all drum pads
  for (int i = 0; i < NUM_PADS; i++) {
    processPad(pads[i]);
  }
  
  // Process all digital buttons
  for (int i = 0; i < NUM_BUTTONS; i++) {
    processButton(buttons[i]);
  }

  // Keep hi-hat open/closed state in sync with the pedal
  for (int i = 0; i < NUM_BUTTONS; i++) {
    if (buttons[i].note == NOTE_HH_PEDAL) {
      hiHatOpen = !buttons[i].noteActive;
    }
  }
  
  // Small delay to avoid overwhelming the serial port
  delay(1);
}
