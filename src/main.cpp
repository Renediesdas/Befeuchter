#include <WiFi.h>
#include <WiFiAP.h>
#include <WiFiClient.h>
#include <WiFiGeneric.h>
#include <WiFiMulti.h>
#include <WiFiSTA.h>
#include <WiFiScan.h>
#include <WiFiServer.h>
#include <WiFiType.h>
#include <WiFiUdp.h>
#include <SPI.h>
#include <Arduino.h>
#include <EEPROM.h>
#include <Wire.h>
#include <Adafruit_Sensor.h>
#include <Adafruit_BME280.h>
#include <Adafruit_SH110X.h>
#include <splash.h>
#include <Adafruit_GFX.h>
#include <Adafruit_GrayOLED.h>
#include <Adafruit_SPITFT.h>
#include <Adafruit_SPITFT_Macros.h>
#include <gfxfont.h>
#include <NewPing.h>

//Topics
const char* temp      = "klone/temp-2";
const char* rlf       = "klone/rlf-2";
const char* pressure  = "klone/pressure-2";

//WLAN
#define wlan_ssid "Loewenburg"
#define wlan_password "54866160025302889915"

//MQTT Server
const char* mqttServer = "192.168.178.28";
const int mqttPort = 1883;
const char* mqttUser = "mqtt";
const char* mqttPassword = "mqtt";
const char* feedbackconnect         = "klone/feedback2-connect";  

// I2C buses
TwoWire I2C_0 = TwoWire(0);
TwoWire I2C_1 = TwoWire(1);

// BME280 sensor instances
Adafruit_BME280 bme_0;
Adafruit_BME280 bme_1;

// I2C addresses
#define BME280_ADDRESS 0x76

// I2C pins for each bus
#define SDA_0 21
#define SCL_0 22

// Relay Pin
#define RELAY_PIN 13
int RELAY_Status = 0;

//Knopf
#define BUTTON_PIN 27

//Ultraschall Sensor
#define SONAR_NUM 1      // Number of sensors.
#define MAX_DISTANCE 10 // Maximum distance (in cm) to ping.
NewPing sonar[SONAR_NUM] = {   // Sensor object array. //25=Trigger
  NewPing(25, 26, MAX_DISTANCE)
};

struct BME280Data {
     float temp;
     float hum;
     float pressure;
};

// PWM Einstellungen
#define FAN_PWM_PIN 14
#define PWM_CHANNEL 0
#define PWM_FREQ 25000      // 25 kHz für PC Lüfter
#define PWM_RESOLUTION 8    // 8 Bit = Werte von 0 bis 255

//OLED Display
#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64
#define SCREEN_ADDRESS 0x3c
#define OLED_RESET -1 
Adafruit_SH1106G display = Adafruit_SH1106G(SCREEN_WIDTH, SCREEN_HEIGHT, &I2C_0, OLED_RESET);



//Wifi
WiFiClient espClient;

//Funktionen
void wlan();
BME280Data readBME280Data(Adafruit_BME280 &bme);
void relayschaltung();
void relaytest();
void button();
void displayBMEData(Adafruit_BME280 &bme);
//void displayBMEDataSwitch(Adafruit_BME280 &bme);
void displayBMEDataSwitch(float temp, float hum, int wasserstandwert);
void setFanSpeed(int percent);
void befeuchter(float hum, int wasserstandwert);
void befeuchterbooster(int wasserstandwert);
void klimasteuerung(float temp, float hum);
int wasserstand();
void ultraschalltest();

//Temperaturbereiche
int minRLF = 50;
int targetRLF = 70;
int maxRLF = 95;
int minTemp = 20;
int maxTemp = 28;

//Wasserstand
int wasserstandwert;
int tankmax; //maximale tankhöhe von Befeuchter
int wassermin; //min. Wasserstand für Befeuchter

//Sonstige Variablen
int fancount = 0;
int befeuchterbuffer = 0;
int klimastatus = 0;
int boosterknopf = 0;
int booster = 0;
int buttonState;
int lastButtonState = HIGH;


void setup() {
    Serial.begin(115200);
    delay(1000); // Let serial console settle

// Relay Pin Setup    
    pinMode(RELAY_PIN, OUTPUT);
    pinMode(BUTTON_PIN, INPUT_PULLUP);

//Einlesen BME280 
    Serial.println("Starting setup...");
    I2C_0.begin(SDA_0, SCL_0, 100000);
    if (!bme_0.begin(BME280_ADDRESS, &I2C_0)) {
        Serial.println("Could not find a valid BME280 sensor on I2C bus 0, check wiring!");
        while (1);
    } else {
        Serial.println("BME280 sensor on I2C bus 0 initialized successfully.");
    }
    Serial.println(" BME Setup complete.");

// Display
  Serial.println("Initializing display...");
  delay(500);
  Serial.println("Nach Delay");
  if (!display.begin(SCREEN_ADDRESS, true)) {
    Serial.println("Display nicht gefunden!");
    while (1) delay(10);
  }
  else {
    display.clearDisplay();
    display.begin(SCREEN_ADDRESS, true); 
    display.clearDisplay();
    Serial.println("Display initialisiert.");
  }

// PMW Lüftersteuerung
  ledcSetup(PWM_CHANNEL, PWM_FREQ, PWM_RESOLUTION);
  ledcAttachPin(FAN_PWM_PIN, PWM_CHANNEL);

  Serial.println("PWM Lüftersteuerung gestartet");
  delay(1000);

  //WLAN Verbinden
  //wlan();

//mqtt Server und Callback Verbinden
//  client.setServer(mqttServer, mqttPort);

}

void loop() {
//MQTT Verbinden/Neuverbinden
  //   if(!client.connected())
  // {
  //   reconnect();
  // }
  //client.loop();

    BME280Data sensorData = readBME280Data(bme_0);

    wasserstandwert = wasserstand();

    befeuchter(sensorData.hum, wasserstandwert);

    button();

    if(boosterknopf and !booster){
      Serial.println("loop if boosterknopf aktiviert");
      befeuchterbooster(wasserstandwert);
    } else if (!boosterknopf && booster){
      befeuchterbooster(wasserstandwert);
      Serial.println("loop if boosterknopf deaktiviert");
    } else {
      Serial.println("nichts boostern");
    }

    displayBMEDataSwitch(sensorData.temp, sensorData.hum, wasserstandwert);

    Serial.println("Loop Ende, neustart in 3sek..");
    Serial.println();
    delay(3000); // Delay between readings
}

BME280Data  readBME280Data(Adafruit_BME280 &bme) {

    BME280Data data;
    data.temp = bme.readTemperature();
    data.pressure = bme.readPressure() / 100.0F;
    data.hum = bme.readHumidity();

    Serial.print("Temperature = ");
    float readtemp = bme.readTemperature();
    char tempchar[10];
    dtostrf(readtemp, 4, 2, tempchar);
    Serial.print(tempchar);
    Serial.println(" °C");
   // client.publish(temp, tempchar);

    Serial.print("Pressure = ");
    float readpressure = (bme.readPressure() / 100.0F);
    char pressurechar[10];
    dtostrf(readpressure, 4, 2, pressurechar);
    Serial.print(pressurechar);
    Serial.println(" hPa");
   // client.publish(pressure, pressurechar);

    Serial.print("Humidity = ");
    float readrlf = (bme.readHumidity());
    char rlfchar[10];
    dtostrf(readrlf, 4, 2, rlfchar);
    Serial.print(rlfchar);
    Serial.println(" %");

    klimasteuerung(readtemp, readrlf);

    // client.publish(rlf, rlfchar);

    return data;
}

void wlan(){
  WiFi.begin(wlan_ssid, wlan_password);
  while (WiFi.status() != 3) {
    delay(500);
    Serial.println("Connecting to WiFi..");
    Serial.println(WiFi.status());
  }
  Serial.print("Verbunden mit:");
  Serial.println(wlan_ssid);
}

void button(){

  Serial.println("Button start");
  int reading = digitalRead(BUTTON_PIN);

//zum testen der Knöpfe
  // Serial.println(reading);
  // Serial.println(lastButtonState);
  // if(digitalRead(BUTTON_PIN) == LOW){
  //   Serial.println("LOW");
  // }else if (digitalRead(BUTTON_PIN) == HIGH){
  //   Serial.println("HIGH");
  // } else {
  //   Serial.println("Nichts");
  // }

  Serial.print("Boosterknopfstate: ");
  Serial.println(boosterknopf);
  if(reading == LOW && lastButtonState == HIGH){
    Serial.println("Knopf Gedrückt");
    boosterknopf = !boosterknopf;
  }
  
  lastButtonState = reading;

}

void displayBMEDataSwitch(float temp, float hum, int wasserstandwert) {
//void displayBMEDataSwitch(Adafruit_BME280 &bme) {
  static unsigned long lastSwitch = 0;
  static bool showTemperature = true;

  unsigned long currentMillis = millis();

  // Alle 3000 ms Anzeige wechseln
  if (currentMillis - lastSwitch >= 3000) {
    lastSwitch = currentMillis;
    showTemperature = !showTemperature;
  }

  display.clearDisplay();
  display.setTextColor(SH110X_WHITE);

  RELAY_Status = digitalRead(RELAY_PIN);
  if(RELAY_Status == LOW and !booster){
    display.fillCircle(5, 10, 5, SH110X_WHITE);
  }
  else if(booster == 1){
    display.fillCircle(5, 10, 5, SH110X_WHITE);
    display.fillCircle(5, 25, 5, SH110X_WHITE);
  }

  if (showTemperature) {
    display.setTextSize(2);
    display.setCursor(32, 0);
    display.println("Temp");

    display.setTextSize(3);
    display.setCursor(16, 28);
    display.print(temp, 1);
    display.print("C");

  } else {
    display.setTextSize(2);
    display.setCursor(48, 0);
    display.println("RLF");

    display.setTextSize(3);
    display.setCursor(16, 28);
    display.print(hum, 1);
    display.print("%");
  }

  //Wasserstand Anzeige
    int b = 10; //Rechteck Breite
    int h = 10; //Rechteck Höhe
    int x = SCREEN_WIDTH - 12; //Postion
    int y = 5;
    int a = 5; //Abstand der kasten

    switch(wasserstandwert) {
      case 4:
        display.fillRect(x, y, b, h, SH110X_WHITE);
        y = y + h + a;
        display.fillRect(x, y, b, h, SH110X_WHITE);
        y = y + h + a;
        display.fillRect(x, y, b, h, SH110X_WHITE);
        y = y + h + a;
        display.fillRect(x, y, b, h, SH110X_WHITE);
      case 3:
        display.drawRect(x, y, b, h, SH110X_WHITE);
        y = y + h + a;
        display.fillRect(x, y, b, h, SH110X_WHITE);
        y = y + h + a;
        display.fillRect(x, y, b, h, SH110X_WHITE);
        y = y + h + a;
        display.fillRect(x, y, b, h, SH110X_WHITE);
      case 2:
        display.drawRect(x, y, b, h, SH110X_WHITE);
        y = y + h + a;
        display.drawRect(x, y, b, h, SH110X_WHITE);
        y = y + h + a;
        display.fillRect(x, y, b, h, SH110X_WHITE);
        y = y + h + a;
        display.fillRect(x, y, b, h, SH110X_WHITE);
      case 1:
        display.drawRect(x, y, b, h, SH110X_WHITE);
        y = y + h + a;
        display.drawRect(x, y, b, h, SH110X_WHITE);
        y = y + h + a;
        display.drawRect(x, y, b, h, SH110X_WHITE);
        y = y + h + a;
        display.fillRect(x, y, b, h, SH110X_WHITE);
      case 0:
        display.drawRect(x, y, b, h, SH110X_WHITE);
        y = y + h + a;
        display.drawRect(x, y, b, h, SH110X_WHITE);
        y = y + h + a;
        display.drawRect(x, y, b, h, SH110X_WHITE);
        y = y + h + a;
        display.drawRect(x, y, b, h, SH110X_WHITE);
    }

  display.display();
}

void setFanSpeed(int percent) {
  percent = constrain(percent, 0, 200);

  ledcWrite(PWM_CHANNEL, percent);

  Serial.println("setFanSpeed gestartet");
  Serial.print("Luefter PWM: ");
  Serial.print(percent);
  Serial.println(" %");
}

void befeuchter(float hum, int wasserstandwert){

  RELAY_Status = digitalRead(RELAY_PIN);
  
  if(RELAY_Status == LOW and wasserstandwert == 0){
    Serial.println("Wasserstand zu Niedrig, Befeuchter wird ausgeschaltet");
    digitalWrite(RELAY_PIN, HIGH);
    if(boosterknopf or booster){ //Resetet Boosterknopf bei Notaus
      boosterknopf = !boosterknopf;
      booster = !booster;
    }
    return;
  } else if(wasserstandwert == 0) {
    Serial.println("Tank Leer - Befeuchter abbruch");
    return;
  } else if(booster == 1) {
    Serial.println("Booster Aktiviert, Befeuchter Abbruch");
    return;
  }

  //Alle 5 Minuten Checken
  static unsigned long lastSwitch = 0;
  unsigned long currentMillis = millis();
  if (currentMillis - lastSwitch >= 100000) { //300000
    lastSwitch = currentMillis;
  } else {
    Serial.print("Befeuchter wartet.. ");
    Serial.println(100 - ((currentMillis - lastSwitch) / 1000)) ;
    return;
  }
 
 
  Serial.print("Befeuchter: ");

  float luftfeuchtigkeit;
  luftfeuchtigkeit = hum;

  if (luftfeuchtigkeit <= minRLF){
      RELAY_Status = digitalRead(RELAY_PIN);
      digitalWrite(RELAY_PIN, LOW);
      delay(1000);
      Serial.println("Befeuchter Eingeschaltet");
      
      befeuchterbuffer = 1;
      Serial.print("befeuchterbuffer gesetzt: ");
      Serial.println(befeuchterbuffer);
      //Buffer sorgt dafür das nicht direkt bei 1% über min. abgeschaltet wird.


  } else if (luftfeuchtigkeit >= targetRLF+20){
      Serial.println("else if: rlf über target, befeuchterbuffer = 1; befeuchter wird ausgeschaltet");

      RELAY_Status = digitalRead(RELAY_PIN);
      digitalWrite(RELAY_PIN, HIGH);
      delay(1000);
      Serial.println("Befeuchter Ausgeschaltet");

      befeuchterbuffer = 0;
      Serial.print("befeuchterbuffer gesetzt: ");
      Serial.println(befeuchterbuffer);
      //befeuchterbuffer sorgt dafür das nicht direkt bei 1% über min. abgeschaltet wird.

  
  } else if (luftfeuchtigkeit > minRLF && luftfeuchtigkeit < maxRLF && befeuchterbuffer == 0) {
    digitalWrite(RELAY_PIN, HIGH);
    Serial.println("rlf ok, Befeuchter aus bzw nichts machen");
  }

    Serial.println("---");

}

void befeuchterbooster(int wasserstandwert){

  RELAY_Status = digitalRead(RELAY_PIN);
  
  if(boosterknopf and wasserstandwert > 0){
   Serial.println("Boost aktiviert");
   booster = 1;
   digitalWrite(RELAY_PIN, LOW);
   Serial.println("Befeuchter Eingeschaltet");
  } else if (!boosterknopf){
   Serial.println("Boost deaktiviert");
   booster = 0;
   digitalWrite(RELAY_PIN, HIGH);
   Serial.println("Befeuchter Ausgeschaltet");
  }
}

void klimasteuerung(float temp, float hum){
  
  // Alle 10 sekunden ausführen
  static unsigned long lastSwitch = 0;
  unsigned long currentMillis = millis();
  if (currentMillis - lastSwitch >= 10000) {
    lastSwitch = currentMillis;
  } else {
    Serial.println("Klimasteuerung wartet..(else)");
    return;
  }
  
  Serial.println("Klimasteuerung wird gestartet..");
  enum KlimastatusAbluft {
      klima_ok,              // Lüfter 50%
      klima_warm,            // Absolut, höchte Prio. Lüfter immer 100%
      klima_kalt,            // Lüfter Aus
      klima_kalt_feucht,     // Lüfter Aus
      klima_trocken,         // Lüfter Aus
      klima_feucht,          // Lüfter An
    };

  Serial.println("Auswertung Klima");
  if (temp > minTemp && temp < maxTemp && hum > minRLF && hum < maxRLF) { // ok
    klimastatus = klima_ok;
  } else if (temp > maxTemp) { //zu warum
    klimastatus = klima_warm;
  } else if (temp < minTemp) {
    klimastatus = klima_kalt;
  } else if (hum > maxRLF) {
    klimastatus = klima_feucht;
  } else if (temp < minTemp && hum > maxRLF) {
    klimastatus = klima_kalt_feucht;
  } else if (hum < minRLF) {
    klimastatus = klima_trocken;
  } else {
    Serial.println("Kein Klima Treffer gefunden");
  }


  Serial.println("Case Zuordnung");
  switch(klimastatus) {
    case klima_ok:
      setFanSpeed(75);
      Serial.println("Klima ok");
      break;
    case klima_warm:
      setFanSpeed(200);
      Serial.println("Klima Warm");
      break;
    case klima_kalt:
      setFanSpeed(0);
      Serial.println("Klima Kalt");
      break;
    case klima_feucht:
      setFanSpeed(200);
      Serial.println("Klima Feucht");
      break;
    case klima_kalt_feucht:
      setFanSpeed(0);
      Serial.println("Klima Kalt Feucht");
      break;
    case klima_trocken:
      setFanSpeed(0);
      Serial.println("Klima Trocken");
      break;
  }
}

int wasserstand() {
  unsigned long abstand;


  //Alle 10 sekunden
  static unsigned long lastSwitch = 0;
  unsigned long currentMillis = millis();
  if (currentMillis - lastSwitch >= 10000) {
    lastSwitch = currentMillis;
  } else {
    Serial.println("Wasserstand wartet...");
    return wasserstandwert;
  }

  Serial.println("Wasserstand Startet");
  for (uint8_t i = 0; i < SONAR_NUM; i++) {
    delay(50);
    abstand = sonar[i].ping_cm();
    Serial.print("abstand: ");
    Serial.println(abstand);

    if(abstand > 7){
      Serial.println("Tank leer");
      wasserstandwert = 0;
    } else if (abstand >=5 and abstand <=6 ) {
      Serial.println("Tank Fast leer | 1 Kasten");
      wasserstandwert = 1;
    } else if (abstand >=4 and abstand <= 5) {
      Serial.println("Tank Mittel leer | 2 Kasten");
      wasserstandwert = 2;
    } else if (abstand >=3 and abstand <= 4) {
      Serial.println("Tank Fast Voll | 3 Kasten");
      wasserstandwert = 3;
    } else if (abstand <= 2) {
      Serial.println("Tank Voll | 4 Kasten");
      wasserstandwert = 4;
    }
  }

  return wasserstandwert;
}


void ultraschalltest() {
  for (uint8_t i = 0; i < SONAR_NUM; i++) { // Loop through each sensor and display results.
    delay(50); // Wait 50ms between pings (about 20 pings/sec). 29ms should be the shortest delay between pings.
    Serial.print("Sensor");
    Serial.print(i);
    Serial.print("=");
    Serial.print(sonar[i].ping_cm());
    Serial.print("cm ");
  }
  Serial.println();
}

void relaytest(){
  RELAY_Status = digitalRead(RELAY_PIN);
  digitalWrite(RELAY_PIN, HIGH);
  Serial.println("HIGH");
  delay(5000);
  digitalWrite(RELAY_PIN, LOW);
  Serial.println("LOW");
  delay(5000);
}