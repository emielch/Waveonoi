// Commands over the USB serial port (PlatformIO: `pio device monitor`).
// Type `help` for the list. Changed settings are stored in EEPROM.

#define CONSOLE_SIZE 64
char consoleBuf[CONSOLE_SIZE + 1];
int consolePos = 0;

void checkConsole() {
	while (Serial.available()) {
		char c = (char)Serial.read();
		if (c == '\n' || c == '\r') {
			if (consolePos > 0) {
				consoleBuf[consolePos] = 0;
				runCommand(consoleBuf);
				consolePos = 0;
			}
		} else if (consolePos < CONSOLE_SIZE) {
			consoleBuf[consolePos++] = c;
		}
	}
}

const char* sceneSetting() {
	int s = engine.settings.scene;
	return s ? engine.sceneName(s - 1) : "automatic";
}

void printSettings() {
	wv::Settings& s = engine.settings;
	Serial.printf("scene %s  party %s  xmas %s  a0 %.1f  c8 %.1f  keyv %.1f  flipu %d  flipv %d  bri %d  idle %.0f  pc %s\n",
	              sceneSetting(), s.party ? "on" : "off", s.xmas ? "on" : "off", s.keyA0U, s.keyC8U, s.keyV, s.flipU,
	              s.flipV, (int)(s.brightness * 100 + 0.5f), s.idleSeconds, s.pcSwitch ? "on" : "off");
}

void printScenes() {
	static const char* tiers[] = {"calm", "medium", "intense"};
	Serial.printf("%c  0  automatic: follows the music\n", engine.settings.scene == 0 ? '>' : ' ');
	for (int i = 0; i < engine.sceneCount(); i++) {
		const wv::Scene& sc = wv::Director::scene(i);
		Serial.printf("%c %2d  %-9s %-8s %s\n", engine.settings.scene == i + 1 ? '>' : ' ', i + 1, sc.name, tiers[sc.tier],
		              engine.director.current() == i ? "(playing)" : "");
	}
}

void printActs() {
	const wv::Show& sh = engine.show;
	Serial.printf("party mode %s, Christmas mode %s, acts %s\n", engine.settings.party ? "on" : "off",
	              engine.settings.xmas ? "on" : "off", sh.locked() < 0 ? "take turns" : "locked");
	for (int i = 0; i < wv::Show::actCount(); i++) {
		if (wv::Show::actXmas(i) && !wv::Show::actXmas(i - 1)) Serial.println("Christmas:");
		Serial.printf("%c %2d  %-10s %s%s\n", sh.locked() == i ? '>' : ' ', i + 1, wv::Show::actName(i),
		              engine.settings.actsOff >> i & 1 ? "(skipped) " : "", sh.act() == i ? "(playing)" : "");
	}
}

void printPalettes() {
	const wv::Show& sh = engine.show;
	for (int i = 0; i < wv::Show::paletteCount(); i++) {
		if (wv::Show::paletteXmas(i) && !wv::Show::paletteXmas(i - 1)) Serial.println("Christmas:");
		Serial.printf("%c %2d  %-13s %s\n", sh.lockedPalette() == i ? '>' : ' ', i + 1, wv::Show::paletteName(i),
		              sh.palette() == i ? "(now)" : "");
	}
}

void printStat() {
	static const char* pcs[] = {"C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B"};
	static const char* tiers[] = {"calm", "medium", "intense"};
	static uint32_t lastFrames = 0, lastTimers[wv::kTimers];
	int voices = 0;
	for (int i = 0; i < wv::kMaxVoices; i++) voices += engine.voices[i].alive();
	const wv::Listener& L = engine.listener;
	Serial.printf("fps %.0f  render %lu us  voices %d  pedal %s  piano %s  midi out %s ch %d\n", getFPS(), renderMicros,
	              voices, engine.pedalDown ? "down" : "up", activeSensing ? "connected" : "-", midiOut ? "on" : "off",
	              outChannel);
	Serial.printf("energy %.2f (%s)  notes/s %.1f  key %s %s  tension %.2f  exposure %.2f  velocity range %.0f-%.0f\n",
	              L.energy, tiers[engine.director.tier()], L.density, L.key < 0 ? "?" : pcs[L.key],
	              L.key < 0 ? "" : (L.minor ? "minor" : "major"), L.tension, engine.exposure, L.vLo, L.vHi);
	if (engine.show.level > 0.5f)
		Serial.printf("show: %s for %.0f s, palette %s\n", wv::Show::actName(engine.show.act()), engine.show.timeInAct(),
		              wv::Show::paletteName(engine.show.palette()));
	else if (engine.standby.level > 0.5f)
		Serial.printf("standby: %s\n", wv::Standby::movementName(engine.standby.movement));
	else
		Serial.printf("scene %s for %.0f s (%s), setting: %s\n", engine.sceneName(engine.director.current()),
		              engine.director.timeInScene(), engine.director.lastReason(), sceneSetting());
	// average render time per part since the previous `stat`
	uint32_t frames = frameCount - lastFrames;
	if (frames) {
		Serial.print("us/frame:");
		for (int k = 0; k < wv::kTimers; k++) {
			float us = (float)(engine.timers[k] - lastTimers[k]) / frames;
			if (us >= 1.f) Serial.printf("  %s %.0f", engine.timerName(k), us);
			lastTimers[k] = engine.timers[k];
		}
		Serial.println();
	}
	lastFrames = frameCount;
}

void printHelp() {
	Serial.println(
	    "help            this list\n"
	    "scene [n|auto]  list scenes / always scene n / follow the music (default)\n"
	    "solo [n|off]    every note to one instrument (for tuning) / list instruments\n"
	    "party           party mode on/off: the wall plays a show by itself while nobody plays\n"
	    "xmas            Christmas mode on/off: the show plays its Christmas acts instead\n"
	    "act [n|auto]    list the show's acts / stay on act n / let them take turns\n"
	    "skip <n>        leave act n out of the show, or put it back\n"
	    "next            move on to another act now\n"
	    "pal [n|auto]    list the show's palettes / stay on palette n / let them take turns\n"
	    "demo            start/stop the built-in demo pianist\n"
	    "test            orientation pattern: red = bottom, green = left, blue = top,\n"
	    "                white bar sweeps left -> right\n"
	    "cal             key calibration: red = A0, green = middle C, blue = C8,\n"
	    "                white = keys you hold down\n"
	    "rainbow         LED check: the whole wall in one colour, cycling, so faulty\n"
	    "                LEDs and segments stand out (also A0 + B0 + A7 on the piano)\n"
	    "a0 <u>          wall position of the lowest key (0 = left edge, 400 = right edge)\n"
	    "c8 <u>          wall position of the highest key\n"
	    "keyv <v>        height the keys emit from (0 = bottom edge)\n"
	    "flipu / flipv   mirror the wall left-right / top-bottom\n"
	    "bri <0-100>     brightness\n"
	    "idle <seconds>  silence before the show (party mode) or the standby dream starts\n"
	    "pc              toggle: MIDI program change selects the scene\n"
	    "mon             toggle MIDI monitor\n"
	    "midiout         toggle: play USB and demo notes on the piano (MIDI out, pin 17)\n"
	    "stat            frame rate, render time per part, what the wall hears\n"
	    "save            store settings now\n"
	    "defaults        restore default settings\n"
	    "On the piano: hold A0 + B0 and tap C4 = automatic, D4, E4, F4, ... = always scene 1, 2, 3, ...;\n"
	    "C8 toggles the demo, B7 party mode, A7 the rainbow LED check, G7 Christmas mode. The soft or\n"
	    "sostenuto pedal moves on to another scene (or, during the show, to another act).");
}

void runCommand(char* line) {
	char* cmd = strtok(line, " ");
	char* arg = strtok(0, " ");
	if (!cmd) return;
	wv::Settings& s = engine.settings;
	bool changed = false;

	if (!strcmp(cmd, "help") || !strcmp(cmd, "?")) {
		printHelp();
	} else if (!strcmp(cmd, "scene") || !strcmp(cmd, "m")) {
		if (!arg) {
			printScenes();
			return;
		}
		engine.setScene(!strcmp(arg, "auto") ? 0 : atoi(arg));
		changed = true;
	} else if (!strcmp(cmd, "solo")) {
		if (!arg) {
			for (int i = 0; i < wv::kInstrumentCount; i++)
				Serial.printf("%c %2d  %s\n", engine.director.soloInst() == i ? '>' : ' ', i + 1, engine.instrumentName(i));
			return;
		}
		engine.setSolo(!strcmp(arg, "off") ? -1 : atoi(arg) - 1);
		Serial.printf("solo %s\n", engine.director.soloInst() < 0 ? "off" : engine.instrumentName(engine.director.soloInst()));
	} else if (!strcmp(cmd, "party")) {
		engine.toggleParty();
		if (s.party) engine.sinceNote = 1e6f;  // no need to wait for the idle time
		changed = true;
	} else if (!strcmp(cmd, "xmas") || !strcmp(cmd, "christmas")) {
		engine.setXmas(!s.xmas);
		if (s.xmas) engine.sinceNote = 1e6f;
		changed = true;
	} else if (!strcmp(cmd, "act")) {
		if (arg) engine.show.lock(engine, !strcmp(arg, "auto") ? -1 : atoi(arg) - 1);
		printActs();
		return;
	} else if (!strcmp(cmd, "skip") && arg) {
		int a = atoi(arg) - 1;
		if (a >= 0 && a < wv::Show::actCount()) {
			s.actsOff ^= 1u << a;
			if (engine.show.act() == a && (s.actsOff >> a & 1)) engine.show.next(engine);
			saveSettings();
		}
		printActs();
		return;
	} else if (!strcmp(cmd, "next")) {
		engine.show.next(engine);
		return;
	} else if (!strcmp(cmd, "pal")) {
		if (arg) engine.show.lockPalette(!strcmp(arg, "auto") ? -1 : atoi(arg) - 1);
		printPalettes();
		return;
	} else if (!strcmp(cmd, "demo")) {
		if (engine.demo.active()) {
			engine.demo.stop(engine);
		} else {
			engine.demo.start(micros());
		}
		Serial.println(engine.demo.active() ? "demo on" : "demo off");
	} else if (!strcmp(cmd, "test")) {
		engine.test = engine.test == wv::Engine::kTestOrientation ? wv::Engine::kTestOff : wv::Engine::kTestOrientation;
	} else if (!strcmp(cmd, "cal")) {
		engine.test = engine.test == wv::Engine::kTestCalibration ? wv::Engine::kTestOff : wv::Engine::kTestCalibration;
	} else if (!strcmp(cmd, "rainbow")) {
		engine.test = engine.test == wv::Engine::kTestRainbow ? wv::Engine::kTestOff : wv::Engine::kTestRainbow;
		Serial.println(engine.test == wv::Engine::kTestRainbow ? "rainbow on" : "rainbow off");
	} else if (!strcmp(cmd, "a0") && arg) {
		s.keyA0U = atof(arg);
		engine.keysChanged();
		changed = true;
	} else if (!strcmp(cmd, "c8") && arg) {
		s.keyC8U = atof(arg);
		engine.keysChanged();
		changed = true;
	} else if (!strcmp(cmd, "keyv") && arg) {
		s.keyV = atof(arg);
		engine.keysChanged();
		changed = true;
	} else if (!strcmp(cmd, "flipu") || !strcmp(cmd, "flipv")) {
		if (cmd[4] == 'u')
			s.flipU = !s.flipU;
		else
			s.flipV = !s.flipV;
		engine.rebuildMap();
		changed = true;
	} else if (!strcmp(cmd, "bri") && arg) {
		s.brightness = constrain(atof(arg), 0, 100) / 100.f;
		changed = true;
	} else if (!strcmp(cmd, "idle") && arg) {
		s.idleSeconds = max(1.f, (float)atof(arg));
		changed = true;
	} else if (!strcmp(cmd, "pc")) {
		s.pcSwitch = !s.pcSwitch;
		changed = true;
	} else if (!strcmp(cmd, "mon")) {
		midiMonitor = !midiMonitor;
		Serial.println(midiMonitor ? "MIDI monitor on" : "MIDI monitor off");
	} else if (!strcmp(cmd, "midiout")) {
		if (midiOut) sendToPiano(0xB0, 123, 0);  // release anything still sounding
		midiOut = !midiOut;
		Serial.printf("MIDI out to the piano %s (channel %d)\n", midiOut ? "on" : "off", outChannel);
	} else if (!strcmp(cmd, "stat")) {
		printStat();
		return;
	} else if (!strcmp(cmd, "save")) {
		changed = true;
	} else if (!strcmp(cmd, "defaults")) {
		s.setDefaults();
		engine.rebuildMap();
		engine.setScene(s.scene);
		changed = true;
	} else {
		Serial.printf("unknown command '%s', try 'help'\n", cmd);
		return;
	}
	if (changed) saveSettings();
	printSettings();
}
