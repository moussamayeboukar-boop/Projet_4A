#include <Wire.h> 
#include <RTClib.h> 
#include <HX711_ADC.h> 
#include <EEPROM.h> 
 
// Define HX711 pins 
const int HX711_dout = 22; // Data pin 
const int HX711_sck = 24;  // Clock pin 
HX711_ADC LoadCell(HX711_dout, HX711_sck); 
 
// Define RTC 
//Permet de lire l’heure exacte 
RTC_DS3231 rtc; 
 
// EEPROM settings 
//Les données sont stockées à partir de l’adresse 20
//On peut enregistrer max 100 entrées
const int calVal_eepromAdress = 0; 
const int dataStartAdress = 20; 
const int maxDataEntries = 100; 

//Une poule est détectée si le poids ≥ 1500 g
//Elle doit rester stable pendant 30 secondes
//Quand elle part, on attend 30 secondes pour vérifier les œufs
unsigned long t = 0; 
const float minChickenWeight = 1500.0; 
const unsigned long stableTime = 30000; 
const unsigned long eggCheckDelay = 30000; 
const float minWeightChange = 1500.0; 

float lastStableWeight = 0; 
float lastStableWeight1 = 0; 

float lastFinalWeight = 0; 
bool chickenDetected = false; 
bool waitingForEggCheck = false; 
bool chickenRemoved = false; 
bool weightRecorded = false; 
unsigned long stableStartTime = 0; 
unsigned long eggCheckStartTime = 0; 
int dataIndex = 0; 
 
void setup() { 
  Serial.begin(57600); 
  delay(5); 
  Serial.println("Starting..."); 
 
  // Initialize RTC demarrage
  Wire.begin(); 
  if (!rtc.begin()) { 
    Serial.println("Couldn't find RTC"); 
    while (1); 
  } 
    rtc.adjust(DateTime(F(__DATE__), F(__TIME__))); // Force update to compile time 
  if (rtc.lostPower()) { 
    Serial.println("RTC lost power, setting time to compile time..."); 
    rtc.adjust(DateTime(F(__DATE__), F(__TIME__))); // Set RTC to compile time 
  } 
 
  // Initialize HX711 
  //On démarre la balance
  //On lit la valeur de calibration enregistrée
  //On fait une tare automatique
  LoadCell.begin(); 
  
  
  float calibrationValue; 
  EEPROM.get(calVal_eepromAdress, calibrationValue); 
 
  unsigned long stabilizingtime = 2000; 
  boolean _tare = true; 
  LoadCell.start(stabilizingtime, _tare); 
 
 //Ça vérifie que le câblage est bon
  if (LoadCell.getTareTimeoutFlag()) { 
    Serial.println("Timeout, check HX711 wiring!"); 
    while (1); 
  } else { 
    LoadCell.setCalFactor(calibrationValue); 
    Serial.println("Startup complete"); 
  } 
 
  EEPROM.get(4, dataIndex); 
  if (dataIndex >= maxDataEntries) dataIndex = 0; 
} 
 
void loop() { 
  static boolean newDataReady = false; 
  if (LoadCell.update()) newDataReady = true; 
 
 //le poids ACTUEL en grammes
  if (newDataReady) { 
    float currentWeight = LoadCell.getData(); 

 //On détecte une poule si le poids dépasse 1,5 kg
    if (!chickenDetected && currentWeight >= minChickenWeight) { 
      chickenDetected = true; 
   
      chickenRemoved = false; 
      weightRecorded = false; 
      stableStartTime = millis(); 
      Serial.println("Chicken detected, waiting 3s for stability..."); 
    } 
 
 //La poule doit rester stable 30 secondes
//On enregistre son poids dans la mémoire
    if (chickenDetected && !weightRecorded && millis() - stableStartTime >= stableTime) { 
      lastStableWeight = currentWeight; 
      lastStableWeight1 = currentWeight - lastFinalWeight; 
      weightRecorded = true; 
      Serial.print("Confirmed Chicken Weight: "); 
      Serial.println(lastStableWeight1); 
      saveToEEPROM(lastStableWeight1, 1); 
      waitingForEggCheck = true; 
    } 

 //Une poule est considérée “partie” si le poids redescend de 1500 g
    if (waitingForEggCheck) { 
      float weightAfterChicken = LoadCell.getData(); 
      if (!chickenRemoved && weightAfterChicken < (lastStableWeight - minWeightChange)) { 
        chickenRemoved = true; 
        eggCheckStartTime = millis(); 
        Serial.println("Chicken left, waiting 3s for stability..."); 
      } 
 
 //Poids final − poids d’avant = poids de l'œuf
      if (chickenRemoved && millis() - eggCheckStartTime >= eggCheckDelay) { 
        float finalWeight = LoadCell.getData(); 
        float newEggWeight = finalWeight - lastFinalWeight; 
 
//Si le poids entre 30 g et 100 g, c’est un œuf
//Sinon : rien
        if (newEggWeight >= 30.0 && newEggWeight <= 100.0) { 
          Serial.print("New Egg Weight: "); 
          Serial.println(newEggWeight); 
          saveToEEPROM(newEggWeight, 2); 
          lastFinalWeight = finalWeight; 
        } else { 
          Serial.println("No valid egg detected."); 
          saveToEEPROM(0.00, 3); 
        } 
        waitingForEggCheck = false; 
        chickenDetected = false; 
        chickenRemoved = false; 
      } 
    } 
    newDataReady = false; 
  } 
 
  if (Serial.available() > 0) { 
    char inByte = Serial.read(); 
    if (inByte == 't') LoadCell.tareNoDelay(); 
    if (inByte == 'r') readEEPROMData(); 
    if (inByte == 'c') clearEEPROMData(); // Clear EEPROM & Tare automatically 
  } 
 
  if (LoadCell.getTareStatus()) { 
    Serial.println("Tare complete"); 
  } 
} 
 
 
void saveToEEPROM(float value, int type) { 
  DateTime now = rtc.now(); // Get current timestamp 
 
  int addr = dataStartAdress + (dataIndex * (sizeof(float) + 7)); // Adjusted memory allocation 
  if (addr + sizeof(float) + 7 >= EEPROM.length()) addr = dataStartAdress; 
 
  EEPROM.write(addr, type);                    // Store type (1=chicken, 2=egg, 3=no egg) 
  EEPROM.put(addr + 1, value);                 // Store weight 
  EEPROM.put(addr + 5, (uint16_t) now.year()); // Store year (2 bytes) 
  EEPROM.put(addr + 7, (uint8_t) now.month()); // Store month (1 byte) 
  EEPROM.put(addr + 8, (uint8_t) now.day());   // Store day (1 byte) 
  EEPROM.put(addr + 9, (uint8_t) now.hour());  // Store hour (1 byte) 
  EEPROM.put(addr + 10, (uint8_t) now.minute());// Store minute (1 byte) 
  EEPROM.put(addr + 11, (uint8_t) now.second());// Store second (1 byte) 
 
  EEPROM.put(4, dataIndex); 
 
  Serial.println("Data saved successfully."); 
  dataIndex++; 
  if (dataIndex >= maxDataEntries) dataIndex = 0; 
} 
 
void readEEPROMData() { 
  Serial.println("Type\tWeight (g)\tDate & Time"); 
 
  for (int i = 0; i < maxDataEntries; i++) { 
    int addr = dataStartAdress + (i * (sizeof(float) + 7)); 
 
    int type = EEPROM.read(addr); 
    float storedValue; 
    uint16_t year; 
    uint8_t month, day, hour, minute, second; 
 
    EEPROM.get(addr + 1, storedValue); 
    EEPROM.get(addr + 5, year); 
    EEPROM.get(addr + 7, month); 
    EEPROM.get(addr + 8, day); 
    EEPROM.get(addr + 9, hour); 
    EEPROM.get(addr + 10, minute); 
    EEPROM.get(addr + 11, second); 
 
    if (storedValue > 0 || type == 3) { 
      char formattedTime[20]; 
      sprintf(formattedTime, "%04d/%02d/%02d %02d:%02d:%02d", year, month, day, hour, 
minute, second); 
      Serial.print((type == 1) ? "Chicken" : (type == 2) ? "Egg" : "Egg"); 
      Serial.print("\t"); 
      Serial.print(storedValue, 2); 
      Serial.print("\t"); 
      Serial.println(formattedTime); 
    } 
  } 
} 
void clearEEPROMData() { 
  Serial.println("Clearing EEPROM..."); 
 
  
  for (int i = dataStartAdress; i < (dataStartAdress + maxDataEntries * (sizeof(float) + 7)); i++) { 
    EEPROM.write(i, 0); 
  } 
  EEPROM.put(4, 0); 
 
  Serial.println("EEPROM cleared. Performing tare..."); 
 
  LoadCell.tareNoDelay(); // Automatically tare after clearing data 
  while (!LoadCell.getTareStatus()) { 
    LoadCell.update(); 
  } 
 
  Serial.println("Tare complete."); 
}