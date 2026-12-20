// Waveonoi: piano-reactive LED wall.
//
// MIDI from the piano (DIN on Serial4 / pin 16, or USB MIDI) drives the
// animation engine in src/engine. In party mode (the default) the wall plays
// a show by itself whenever nobody plays, from the moment it is switched on;
// in Christmas mode that show is the Christmas one.
// Other files in this sketch:
//   Midi.ino     MIDI in from the piano (and out to it), USB MIDI
//   Console.ino  USB serial commands (calibration, scenes, party and Christmas mode, stat, ...)
//   Serial.ino   link to the ESP32 web server on Serial1
//   Time.ino     clock and on/off timer helpers

#include <EEPROM.h>
#include <MIDI.h>
#include <OctoWS2811_Dither.h>

#include "engine/Engine.h"
#include "wallLayout.h"

const int ledsPerStrip = 227;  // = wallData.ledsPerStrip

DMAMEM int displayMemory[ledsPerStrip * 6];
int drawingMemory[ledsPerStrip * 6];

const int config = WS2811_GRB | WS2811_800kHz;

OctoWS2811_Dither strip(ledsPerStrip, displayMemory, drawingMemory, config);

wv::Engine engine;

bool masterSwitch = true;
unsigned long onTime = 28800;
unsigned long offTime = 72000;

bool turnedOn = true;
float bri = 100;  // on/off fade, percent
float fadeSpd = 20;

// Shared between the .ino files (they are concatenated after this one).
bool midiMonitor = false;
bool midiOut = true;         // send USB and demo notes to the piano's MIDI IN
uint8_t outChannel = 1;      // follows the channel the piano transmits on
bool activeSensing = false;  // the piano's DIN MIDI is connected
elapsedMillis sinceSensing;
float dt = 0;
uint32_t renderMicros = 0;
uint32_t frameCount = 0;

void setup() {
	Serial1.begin(115200);
	strip.begin();
	loadSettings();
	seedFromBootCount();
	wv::Settings s = engine.settings;
	engine.begin(wallData, s);
	engine.clock = engineClock;
	midiBegin();
	delay(300);
	int junctions = 0;
	for (int k = 0; k < engine.map.nodeCount; k++) junctions += engine.map.nodes[k].degree >= 3;
	Serial.printf("Waveonoi: %d LEDs, %d junctions, %d cells, %d scenes (%s). Type 'help'.\n", engine.map.n, junctions,
	              engine.map.cellCount, engine.sceneCount(), s.scene ? engine.sceneName(s.scene - 1) : "automatic");
}

void loop() {
	checkSerial();
	checkConsole();
	readMidi();

	if (turnedOn && bri < 100) {
		bri += fadeSpd * dt;
		if (bri > 100) bri = 100;
	} else if (!turnedOn && bri > 0) {
		bri -= fadeSpd * dt;
		if (bri < 0) bri = 0;
	}
	engine.master = bri / 100.f;

	uint32_t t0 = micros();
	engine.render(dt);
	for (int i = 0; i < engine.map.n; i++) {
		uint8_t r, g, b;
		engine.pixel(i, r, g, b);
		strip.setPixel(engine.map.strip[i], r, g, b);
	}
	renderMicros = micros() - t0;
	frameCount++;
	strip.show();

	if (engine.settingsDirty) {
		engine.settingsDirty = false;
		saveSettings();
	}
	calcDt();
}

void turnOn() {
	if (masterSwitch) {
		if (turnedOn) return;
		turnedOn = true;
		Serial.println("turn On");
	}
}

void turnOff() {
	if (!turnedOn) return;
	turnedOn = false;
	Serial.println("turn Off");
}

uint32_t engineClock() {
	return micros();
}

void loadSettings() {
	wv::Settings s;
	EEPROM.get(0, s);
	bool ok = s.upgrade() && isfinite(s.keyA0U) && isfinite(s.keyC8U) && isfinite(s.keyV) &&
	          isfinite(s.brightness) && isfinite(s.idleSeconds) && s.brightness >= 0 && s.brightness <= 1;
	if (!ok) s.setDefaults();
	if (s.scene > wv::Director::sceneCount()) s.scene = 0;
	s.party = s.party ? 1 : 0;
	s.xmas = s.xmas ? 1 : 0;
	engine.settings = s;
}

// Every power-up counts, so the show starts with a different act and palette
// each time (there is nothing random about a microcontroller that just booted).
void seedFromBootCount() {
	const int address = 64;  // after the settings
	uint32_t boots;
	EEPROM.get(address, boots);
	boots++;
	EEPROM.put(address, boots);
	engine.rng.s = (boots * 2654435761u) ^ 0x2545F491u;
	if (!engine.rng.s) engine.rng.s = 1;
}

void saveSettings() {
	EEPROM.put(0, engine.settings);
}

uint32_t lastCalc;

void calcDt() {
	uint32_t currTime = micros();
	dt = (currTime - lastCalc) / 1000000.;
	lastCalc = currTime;
}

float getFPS() {
	return dt > 0 ? 1 / dt : 0;
}
