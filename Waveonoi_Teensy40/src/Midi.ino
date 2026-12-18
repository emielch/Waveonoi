// MIDI in and out over the piano's DIN sockets on Serial4:
//   in:  piano MIDI OUT -> 6N138 optocoupler -> pin 16 (RX4)
//   out: pin 17 (TX4) -> piano MIDI IN, so the piano itself plays the notes
// plus USB MIDI from a computer (handy for testing:
// `aplaymidi -p <port> song.mid` or sim/piano.py).
//
// Everything drives the wall. Notes from USB and from the built-in demo
// pianist are also sent to the piano, so you hear them through its sound.
// Notes played on the piano are never sent back to it, but they are passed
// on to USB so a computer can record them.

MIDI_CREATE_INSTANCE(HardwareSerial, Serial4, midiDin);

uint8_t midiTxBuffer[512];  // so a burst of notes never stalls the animation
uint32_t sentAt[128];       // when we last sent each note (echo filter)

void midiBegin() {
	Serial4.addMemoryForWrite(midiTxBuffer, sizeof(midiTxBuffer));
	midiDin.begin(MIDI_CHANNEL_OMNI);
	midiDin.turnThruOff();
	engine.demo.setTap(demoTap, nullptr);
}

// Send to the piano's MIDI IN: notes, sustain pedal, all-notes-off.
void sendToPiano(uint8_t type, uint8_t d1, uint8_t d2) {
	if (!midiOut) return;
	switch (type) {
		case 0x90:
			midiDin.sendNoteOn(d1, d2, outChannel);
			sentAt[d1] = millis();
			break;
		case 0x80:
			midiDin.sendNoteOff(d1, 0, outChannel);
			sentAt[d1] = millis();
			break;
		case 0xB0:
			if (d1 == 64 || d1 == 120 || d1 == 123) midiDin.sendControlChange(d1, d2, outChannel);
			break;
	}
}

void demoTap(void* ctx, uint8_t type, uint8_t d1, uint8_t d2) {
	sendToPiano(type, d1, d2);
}

void handleMidi(bool fromUsb, uint8_t type, uint8_t ch, uint8_t d1, uint8_t d2) {
	if (type == 0xFE) {  // active sensing: the piano is connected
		if (!fromUsb) {
			activeSensing = true;
			sinceSensing = 0;
		}
		return;
	}
	if (type == 0x90 && d2 == 0) type = 0x80;
	if (midiMonitor) Serial.printf("%s  %02X ch%-2d %3d %3d\n", fromUsb ? "usb" : "din", type, ch, d1, d2);
	if (fromUsb) {
		if (ch != 10) sendToPiano(type, d1, d2);  // channel 10 is drums in General MIDI files
	} else {
		if (type == 0x90 || type == 0x80) {
			outChannel = ch;
			// A piano that echoes its MIDI IN to its MIDI OUT would trigger the
			// wall twice: ignore notes we sent it a moment ago.
			if (millis() - sentAt[d1] < 40) return;
		}
		// Pass the piano on to the computer, so real playing can be recorded
		// (arecordmidi) and replayed in the simulator.
		if (type == 0x90) usbMIDI.sendNoteOn(d1, d2, ch);
		if (type == 0x80) usbMIDI.sendNoteOff(d1, d2, ch);
		if (type == 0xB0) usbMIDI.sendControlChange(d1, d2, ch);
	}
	switch (type) {
		case 0x90:
			engine.noteOn(d1, d2);
			break;
		case 0x80:
			engine.noteOff(d1);
			break;
		case 0xB0:
			if (d1 == 64) engine.sustain(d2 >= 64);
			if (d1 == 66 || d1 == 67) engine.control(d1, d2);  // sostenuto / soft pedal: next scene
			if (d1 == 120 || d1 == 123) engine.allNotesOff();
			break;
		case 0xC0:
			engine.programChange(d1);
			break;
	}
}

void readMidi() {
	for (int n = 0; n < 64 && midiDin.read(); n++)
		handleMidi(false, (uint8_t)midiDin.getType(), midiDin.getChannel(), midiDin.getData1(), midiDin.getData2());
	for (int n = 0; n < 64 && usbMIDI.read(); n++)
		handleMidi(true, usbMIDI.getType(), usbMIDI.getChannel(), usbMIDI.getData1(), usbMIDI.getData2());

	// The piano sends active sensing every ~300 ms. If it stops, the cable was
	// pulled or the piano switched off: release everything so nothing hangs.
	if (activeSensing && sinceSensing > 600) {
		activeSensing = false;
		engine.allNotesOff();
		if (midiMonitor) Serial.println("din  connection lost: all notes off");
	}
}
