#define INPUT_SIZE 200
char serialBuf[INPUT_SIZE + 1];
int currSerialPos = 0;


void checkSerial() {
	while (Serial1.available()) {
		char inChar = (char)Serial1.read();
		if (inChar == '\n' || inChar == '\r') {
			if (!currSerialPos == 0) {
				serialBuf[currSerialPos] = 0;  // add termination character
				parseSerial();
				currSerialPos = 0;
			}
		}
		else if (currSerialPos < INPUT_SIZE) {
			serialBuf[currSerialPos] = inChar;
			currSerialPos++;
		}
	}
}


void parseSerial() {
	int messID = atoi(strtok(serialBuf, ","));

	if (messID == 1) parseMasterSwitch();
	if (messID == 2) parseEpoch();
	if (messID == 3) parseTimer();
	if (messID == 4) parseScene();
	if (messID == 5) parseParty();
	if (messID == 6) parseXmas();
}

void parseXmas() {  // "6,<0|1>": Christmas mode off / on
	char* tok = strtok(0, ",");
	if (!tok) return;
	engine.setXmas(atoi(tok) != 0);
	if (engine.settings.xmas) engine.sinceNote = 1e6f;
	saveSettings();
}

void parseParty() {  // "5,<0|1>": party mode off / on
	char* tok = strtok(0, ",");
	if (!tok) return;
	engine.setParty(atoi(tok) != 0);
	if (engine.settings.party) engine.sinceNote = 1e6f;
	saveSettings();
}

void parseScene() {  // "4,<scene>": 0 = automatic, 1.. = always that scene
	char* tok = strtok(0, ",");
	if (!tok) return;
	engine.setScene(atoi(tok));
	saveSettings();
}


void parseMasterSwitch() {
	int masterSW = atoi(strtok(0, ","));
	
	masterSwitch = masterSW;
	if (masterSwitch) turnOn();
	else turnOff();
}

void parseEpoch() {
	time_t ts = atoll(strtok(0, ","));
  
	setTime(ts);

	Serial.print("NEW TIME:\t");
	Serial.print(getHours(ts));
	printDigits(getMinutes(ts));
	printDigits(getSeconds(ts));
	Serial.println();
}

void parseTimer() {
	onTime = atol(strtok(0, ","));
	offTime = atol(strtok(0, ","));

	Serial.println("NEW ALARMS: ");
	Serial.print("ON: \t");
	printTime(onTime);
	Serial.print("OFF: \t");
	printTime(offTime);
	Serial.println();
}
