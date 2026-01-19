#include <WiFiS3.h>

// Pin Definitions
const int TRIG_PIN = 9;
const int ECHO_PIN = 10;
const int BUZZER_PIN = 7;  // Changed from RELAY to BUZZER

// Distance Parameters
const float MAX_DISTANCE = 400;
const float MIN_DISTANCE = 2;
const float DETECTION_THRESHOLD = 200;  // Objects closer than 200cm trigger alarm

// Timing Parameters
unsigned long lastDetectionTime = 0;
unsigned long noDetectionStartTime = 0;
const unsigned long ALARM_DURATION = 5000;  // Buzzer sounds for 5 seconds
const unsigned long RESET_TIMEOUT = 10000;  // Reset after 10 seconds no detection
bool alarmActive = false;
bool wasPresenceDetected = false;
unsigned long alarmStartTime = 0;

// Sensor Reading Array
const int NUM_READINGS = 5;
float readings[NUM_READINGS];
int readingIndex = 0;
unsigned long lastValidSensorReading = 0;
const unsigned long SENSOR_ERROR_TIMEOUT = 10000;

// WiFi & ThingSpeak Configuration
const char* ssid = "Wifi";
const char* password = "11111111";
const char* server = "api.thingspeak.com";
const char* apiKey = "62GVMPXTSNV3XTPS";
WiFiClient client;

// Intrusion Tracking
unsigned long intrusionCount = 0;
unsigned long lastUpload = 0;
const unsigned long UPLOAD_INTERVAL = 15000;  // Upload every 15 seconds

void setup() {
  Serial.begin(9600);
  
  // Pin Setup
  pinMode(TRIG_PIN, OUTPUT);
  pinMode(ECHO_PIN, INPUT);
  pinMode(BUZZER_PIN, OUTPUT);
  digitalWrite(BUZZER_PIN, LOW);
  
  // Initialize readings array
  for (int i = 0; i < NUM_READINGS; i++) {
    readings[i] = MAX_DISTANCE;
  }
  
  lastDetectionTime = millis();
  noDetectionStartTime = millis();
  lastValidSensorReading = millis();
  lastUpload = millis();
  
  Serial.println("=================================");
  Serial.println("Smart Home Intruder Detection System");
  Serial.println("Edge AI + M2M Enabled");
  Serial.println("=================================");
  
  // Connect to WiFi
  Serial.print("Connecting to WiFi");
  WiFi.begin(ssid, password);
  int tries = 0;
  
  while (WiFi.status() != WL_CONNECTED && tries < 30) {
    Serial.print(".");
    delay(500);
    tries++;
  }
  
  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("\n✓ WiFi Connected!");
    Serial.print("IP Address: ");
    Serial.println(WiFi.localIP());
  } else {
    Serial.println("\n✗ WiFi Failed - Will retry");
  }
  
  Serial.println("=================================");
  Serial.println("System Ready - Monitoring...");
  Serial.println("=================================\n");
}

float getDistance() {
  digitalWrite(TRIG_PIN, LOW);
  delayMicroseconds(2);
  digitalWrite(TRIG_PIN, HIGH);
  delayMicroseconds(10);
  digitalWrite(TRIG_PIN, LOW);
  
  long duration = pulseIn(ECHO_PIN, HIGH, 30000);
  
  if (duration == 0) {
    return -1;
  }
  
  float distance = duration * 0.034 / 2;
  
  if (distance > MAX_DISTANCE || distance < MIN_DISTANCE) {
    return -1;
  }
  
  lastValidSensorReading = millis();
  return distance;
}

float getAverageDistance() {
  float sum = 0;
  int validCount = 0;
  
  for (int i = 0; i < NUM_READINGS; i++) {
    if (readings[i] > 0 && readings[i] <= MAX_DISTANCE) {
      sum += readings[i];
      validCount++;
    }
  }
  
  return (validCount > 0) ? sum / validCount : -1;
}

bool detectIntruder(float currentDistance) {
  if (millis() - lastValidSensorReading > SENSOR_ERROR_TIMEOUT) {
    return false;
  }
  
  if (currentDistance == -1) {
    float avgDistance = getAverageDistance();
    if (avgDistance > 0 && avgDistance < DETECTION_THRESHOLD) {
      return true;
    }
    return false;
  }
  
  readings[readingIndex] = currentDistance;
  readingIndex = (readingIndex + 1) % NUM_READINGS;
  
  float avgDistance = getAverageDistance();
  
  if (avgDistance > 0 && avgDistance < DETECTION_THRESHOLD) {
    return true;
  }
  
  return false;
}

void triggerAlarm() {
  if (!alarmActive) {
    alarmActive = true;
    alarmStartTime = millis();
    intrusionCount++;
    
    digitalWrite(BUZZER_PIN, HIGH);
    
    Serial.println("\n!!! INTRUDER DETECTED !!!");
    Serial.print("Intrusion Count: ");
    Serial.println(intrusionCount);
    
    // Send M2M message to Raspberry Pi (Edge AI Gateway)
    Serial.print("M2M_DATA:");
    Serial.print(intrusionCount);
    Serial.print(",");
    Serial.print(millis());
    Serial.println(",INTRUSION_ALERT");
    
    Serial.println("→ Buzzer ACTIVATED");
  
  }
}

void stopAlarm() {
  if (alarmActive) {
    digitalWrite(BUZZER_PIN, LOW);
    alarmActive = false;
    Serial.println("→ Buzzer DEACTIVATED\n");
  }
}

void uploadToThingSpeak() {
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("⚠ WiFi disconnected - reconnecting...");
    WiFi.begin(ssid, password);
    return;
  }

  if (client.connect(server, 80)) {
    String postStr = apiKey;
    postStr += "&field1=";
    postStr += String(intrusionCount);
    postStr += "&field2=";
    postStr += String(alarmActive ? 1 : 0);
    postStr += "\r\n\r\n";

    client.print("POST /update HTTP/1.1\n");
    client.print("Host: api.thingspeak.com\n");
    client.print("Connection: close\n");
    client.print("X-THINGSPEAKAPIKEY: " + String(apiKey) + "\n");
    client.print("Content-Type: application/x-www-form-urlencoded\n");
    client.print("Content-Length: ");
    client.print(postStr.length());
    client.print("\n\n");
    client.print(postStr);

    delay(500);
    
    Serial.println("✓ Data uploaded to ThingSpeak");
    Serial.print("  - Total Intrusions: ");
    Serial.println(intrusionCount);
    Serial.print("  - Alarm Status: ");
    Serial.println(alarmActive ? "ACTIVE" : "INACTIVE");
    
    client.stop();
  } else {
    Serial.println("✗ ThingSpeak connection failed");
  }
}

void loop() {
  float distance = getDistance();
  
  if (distance > 0) {
    Serial.print("Distance: ");
    Serial.print(distance);
    Serial.print(" cm | Avg: ");
    Serial.print(getAverageDistance());
    Serial.println(" cm");
  }
  
  bool intruderDetected = detectIntruder(distance);
  
  // Handle intrusion detection
  if (intruderDetected && !wasPresenceDetected) {
    triggerAlarm();
    lastDetectionTime = millis();
  } else if (!intruderDetected && wasPresenceDetected) {
    noDetectionStartTime = millis();
  }
  
  wasPresenceDetected = intruderDetected;
  
  // Manage alarm duration
  if (alarmActive && (millis() - alarmStartTime > ALARM_DURATION)) {
    stopAlarm();
  }
  
  // Status reporting
  if (intruderDetected) {
    Serial.println("Status: INTRUSION IN PROGRESS");
  } else if (!intruderDetected && !alarmActive) {
    Serial.println("Status: Area Secure");
  }
  
  // Upload to ThingSpeak periodically
  if (millis() - lastUpload > UPLOAD_INTERVAL) {
    uploadToThingSpeak();
    lastUpload = millis();
  }
  
  delay(500);
}