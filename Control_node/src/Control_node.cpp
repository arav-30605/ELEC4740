#include "Particle.h"

SYSTEM_MODE(MANUAL);
// SYSTEM_THREAD(ENABLED);

// ================= STRUCTS =================
typedef struct {
    float temperature;
    uint8_t sound;
    uint8_t emergency;
} SN2Packet;

typedef struct {
    uint8_t fanDuty;
    uint8_t reset;
} CNCommand;

// ================= BLE =================
const char* SN2serviceUUID = "ade2a48e-9070-4db9-8a74-0155c2d8da7d";
const char* dataUUID    = "342feda0-73ee-4378-bb1f-fc14ca33c60c";
const char* cmdUUID     = "968cce19-317b-49fa-a5fe-7c3a791c930a";

BlePeerDevice peer;
BleScanFilter filter;

BleCharacteristic dataChar;
BleCharacteristic cmdChar;

// ================= State =================
SN2Packet packet;
CNCommand command;

// ================= Cloud Variables =================
float cloudTemp = 0;
int cloudSound = 0;
int cloudEmergency = 0;
int cloudFanDuty = 0;

// ================= HW =================
int overrideBtn = D6;

// ================= RX =================
void onData(const uint8_t* data, size_t len, const BlePeerDevice&, void*) {
    if (len == sizeof(SN2Packet)) {
        memcpy(&packet, data, sizeof(packet));
    }
}

// ================= SETUP =================
void setup() {
    Serial.begin(9600);

    pinMode(overrideBtn, INPUT_PULLDOWN);

    // --- Connect to Particle Cloud ---
    Particle.connect();
    waitUntil(Particle.connected);

    // --- Register Cloud Variables ---
    Particle.variable("temperature", cloudTemp);
    Particle.variable("sound", cloudSound);
    Particle.variable("emergency", cloudEmergency);
    Particle.variable("fanDuty", cloudFanDuty);

    // --- BLE Setup ---
    BLE.on();
    filter.serviceUUID(SN2serviceUUID);

    dataChar.onDataReceived(onData, NULL);
}

// ================= LOOP =================
void loop() {

    // --- Connect BLE ---
    if (!peer.connected()) {
        auto results = BLE.scanWithFilter(filter);

        for (auto &r : results) {
            peer = BLE.connect(r.address());

            if (peer.connected()) {
                peer.getCharacteristicByUUID(dataChar, dataUUID);
                peer.getCharacteristicByUUID(cmdChar, cmdUUID);
            }
        }
    }

    // --- Control Logic ---
    command.fanDuty = 0;
    command.reset = 0;

    if (packet.temperature > 30.0) {
        command.fanDuty = 100;
    }

    if (digitalRead(overrideBtn)) {
        command.reset = 1;
    }

    // --- Send Command ---
    if (peer.connected()) {
        cmdChar.setValue((uint8_t*)&command, sizeof(command));
    }

    // --- Update Cloud Variables ---
    cloudTemp = packet.temperature;
    cloudSound = packet.sound;
    cloudEmergency = packet.emergency;
    cloudFanDuty = command.fanDuty;

    // --- OPTIONAL: Publish event (for live stream) ---
    Particle.publish("SN2_data",
        String::format("T=%.2f,S=%d,E=%d",
        cloudTemp, cloudSound, cloudEmergency),
        PRIVATE
    );

    delay(1000);
}