#include <Arduino.h>

#define SHIFT_DATA 2
#define SHIFT_CLK 3
#define SHIFT_LATCH 4
#define EEPROM_D0 5
#define EEPROM_D7 12
#define WRITE_EN 13

#define BASE_WRITE_PULSE 10 // base /WE pulse width in μs
#define RETRY_COUNT 3       // maximum attempts per address

// RAM configuration structure
struct RAMConfig {
  long size;        // Total size in bytes
  long maxAddress;  // Highest address (size - 1)
  int addressBits;  // Number of address bits
};

// Store strings in PROGMEM to save RAM
const char ram_name_0[] PROGMEM = "2KB";
const char ram_name_1[] PROGMEM = "8KB";
const char ram_name_2[] PROGMEM = "16KB";
const char ram_name_3[] PROGMEM = "32KB";
const char ram_name_4[] PROGMEM = "64KB";
const char ram_name_5[] PROGMEM = "custom";

const char ram_desc_0[] PROGMEM = "2KB SRAM (6116, HM6116, etc.)";
const char ram_desc_1[] PROGMEM = "8KB SRAM (6264, 6265, HM6264, HM6265, etc.)";
const char ram_desc_2[] PROGMEM = "16KB SRAM (628128, etc.)";
const char ram_desc_3[] PROGMEM = "32KB SRAM (62256, 61256, HM62256, 514256, etc.)";
const char ram_desc_4[] PROGMEM = "64KB SRAM (628512, etc.)";
const char ram_desc_5[] PROGMEM = "Custom size";

const char* const ram_names[] PROGMEM = {
  ram_name_0, ram_name_1, ram_name_2, ram_name_3,
  ram_name_4, ram_name_5
};

const char* const ram_descriptions[] PROGMEM = {
  ram_desc_0, ram_desc_1, ram_desc_2, ram_desc_3,
  ram_desc_4, ram_desc_5
};

// Common SRAM sizes - stored in PROGMEM
const RAMConfig RAM_CONFIGS[] PROGMEM = {
  {2048,   2047,   11},  // 2KB
  {8192,   8191,   13},  // 8KB  
  {16384,  16383,  14},  // 16KB
  {32768,  32767,  15},  // 32KB
  {65536,  65535,  16},  // 64KB
  {0,      0,      0}    // custom
};

const int NUM_CONFIGS = sizeof(RAM_CONFIGS) / sizeof(RAM_CONFIGS[0]);

// Current configuration
RAMConfig currentRAM;
char currentName[10];  // Buffer for current RAM name
long firstTryPass = 0;
long retryPass = 0;
long failCount = 0;

/*
 * Output the address bits and outputEnable signal using shift registers.
 */
void setAddress(long address, bool outputEnable) {
  // For addresses > 16 bits, you might need additional shift registers
  // This handles up to 16-bit addresses (64KB)
  shiftOut(SHIFT_DATA, SHIFT_CLK, MSBFIRST, (address >> 8) | (outputEnable ? 0x00 : 0x80));
  shiftOut(SHIFT_DATA, SHIFT_CLK, MSBFIRST, address & 0xFF);

  digitalWrite(SHIFT_LATCH, LOW);
  digitalWrite(SHIFT_LATCH, HIGH);
  digitalWrite(SHIFT_LATCH, LOW);
}

/*
 * Read a byte from the SRAM at the specified address.
 */
byte readEEPROM(long address) {
  // Ensure data pins are inputs
  for (int pin = EEPROM_D0; pin <= EEPROM_D7; pin++) {
    pinMode(pin, INPUT);
  }
  
  // Small delay after changing pin modes
  delayMicroseconds(5);

  setAddress(address, true);
  
  // Additional delay for address setup
  delayMicroseconds(10);

  byte data = 0;
  for (int pin = EEPROM_D7; pin >= EEPROM_D0; pin--) {
    data = (data << 1) | digitalRead(pin);
  }
  return data;
}

/*
 * Write a byte with configurable pulse width
 */
void writeByte(long address, byte value, int pulseWidth) {
  setAddress(address, false);

  // Ensure data pins are outputs
  for (int pin = EEPROM_D0; pin <= EEPROM_D7; pin++) {
    pinMode(pin, OUTPUT);
  }
  
  // Small delay after changing pin modes
  delayMicroseconds(5);

  byte dataCopy = value;
  for (int pin = EEPROM_D0; pin <= EEPROM_D7; pin++) {
    digitalWrite(pin, dataCopy & 1);
    dataCopy >>= 1;
  }

  delayMicroseconds(10);  // increased setup time

  digitalWrite(WRITE_EN, LOW);
  delayMicroseconds(pulseWidth);  // /WE low
  digitalWrite(WRITE_EN, HIGH);

  delayMicroseconds(10);  // increased hold time
  
  // Return data pins to input mode to avoid bus conflicts
  for (int pin = EEPROM_D0; pin <= EEPROM_D7; pin++) {
    pinMode(pin, INPUT);
  }
}

/*
 * Identify which bits differ
 */
void logBitDifferences(byte expected, byte readBack) {
  Serial.print("    Bit differences: ");
  for (int i = 7; i >= 0; i--) {
    if (((expected >> i) & 1) != ((readBack >> i) & 1)) {
      Serial.print(i);
      Serial.print(" ");
    }
  }
  Serial.println();
}

/*
 * Write byte with retry logic - returns true if successful
 */
bool writeByteWithRetry(long address, byte value) {
  // First attempt
  writeByte(address, value, BASE_WRITE_PULSE);
  byte readBack = readEEPROM(address);
  if (readBack == value) {
    return true;
  }

  // Retry attempts with longer pulse widths
  for (int attempt = 2; attempt <= RETRY_COUNT; attempt++) {
    int pulse = BASE_WRITE_PULSE * attempt;
    writeByte(address, value, pulse);

    readBack = readEEPROM(address);
    if (readBack == value) {
      return true;
    }
  }

  return false; // Failed after all retries
}

/*
 * Write entire SRAM with fixed value (write phase only)
 */
void writeEntireSRAM(byte value) {
  Serial.print(F("Writing 0x"));
  Serial.print(value, HEX);
  Serial.println(F("..."));

  long progressInterval = max(1L, currentRAM.size / 50); // Show 50 dots max

  for (long address = 0; address <= currentRAM.maxAddress; address++) {
    if (!writeByteWithRetry(address, value)) {
      Serial.print(F("Write failed at 0x"));
      Serial.println(address, HEX);
      failCount++;
    }

    if (address % progressInterval == 0) Serial.print(F("."));
  }
  Serial.println(F("\nWrite complete.\n"));
}

/*
 * Verify entire SRAM contains expected value (read phase only)
 */
void verifyEntireSRAM(byte expectedValue) {
  Serial.print(F("Verifying 0x"));
  Serial.print(expectedValue, HEX);
  Serial.println(F("..."));

  long progressInterval = max(1L, currentRAM.size / 50); // Show 50 dots max

  for (long address = 0; address <= currentRAM.maxAddress; address++) {
    byte readBack = readEEPROM(address);
    
    if (readBack == expectedValue) {
      firstTryPass++;
    } else {
      Serial.print(F("FAIL 0x"));
      Serial.print(address, HEX);
      Serial.print(F(": exp 0x"));
      Serial.print(expectedValue, HEX);
      Serial.print(F(", got 0x"));
      Serial.println(readBack, HEX);
      logBitDifferences(expectedValue, readBack);
      failCount++;
    }

    if (address % progressInterval == 0) Serial.print(F("."));
  }
  Serial.println(F("\nVerify complete.\n"));
}

/*
 * Fill SRAM with fixed value and verify persistence
 */
void fillAndVerifyPattern(byte value) {
  Serial.print(F("\n=== Testing 0x"));
  Serial.print(value, HEX);
  Serial.println(F(" ==="));
  
  writeEntireSRAM(value);
  delay(100); // Test data retention
  verifyEntireSRAM(value);
}

/*
 * Fill SRAM with random values and verify against buffer
 */
void randomTest() {
  Serial.println(F("\n=== Random Data Test ==="));

  // Reduce chunk size for Arduino Uno
  const int CHUNK_SIZE = 256; // Smaller chunks for limited RAM
  long totalChunks = (currentRAM.size + CHUNK_SIZE - 1) / CHUNK_SIZE;
  
  Serial.print(F("Testing "));
  Serial.print(totalChunks);
  Serial.print(F(" chunks of "));
  Serial.print(CHUNK_SIZE);
  Serial.println(F(" bytes"));

  for (long chunk = 0; chunk < totalChunks; chunk++) {
    long startAddr = chunk * CHUNK_SIZE;
    long endAddr = min(startAddr + CHUNK_SIZE - 1, currentRAM.maxAddress);
    int chunkSize = endAddr - startAddr + 1;
    
    Serial.print(F("Chunk "));
    Serial.print(chunk + 1);
    Serial.print(F("/"));
    Serial.println(totalChunks);

    // Allocate buffer for this chunk
    byte* buffer = (byte*)malloc(chunkSize);
    if (!buffer) {
      Serial.println(F("ERROR: No memory for buffer!"));
      return;
    }

    // Generate random data
    for (int i = 0; i < chunkSize; i++) {
      buffer[i] = random(0, 256);
    }

    // Write phase
    Serial.print(F("Write: "));
    for (int i = 0; i < chunkSize; i++) {
      if (!writeByteWithRetry(startAddr + i, buffer[i])) {
        Serial.print(F("FAIL 0x"));
        Serial.println(startAddr + i, HEX);
        failCount++;
      }
      
      if (i % (chunkSize / 8) == 0) Serial.print(F("."));
    }

    delay(20); // Brief retention test

    // Verify phase
    Serial.print(F(" Verify: "));
    for (int i = 0; i < chunkSize; i++) {
      byte readBack = readEEPROM(startAddr + i);
      if (readBack == buffer[i]) {
        firstTryPass++;
      } else {
        Serial.print(F("FAIL 0x"));
        Serial.print(startAddr + i, HEX);
        Serial.print(F(": exp 0x"));
        Serial.print(buffer[i], HEX);
        Serial.print(F(", got 0x"));
        Serial.println(readBack, HEX);
        failCount++;
      }
      
      if (i % (chunkSize / 8) == 0) Serial.print(F("."));
    }
    Serial.println();

    free(buffer); // Free memory immediately
  }
  
  Serial.println(F("Random test complete.\n"));
}

/*
 * Display available RAM configurations
 */
void displayRAMOptions() {
  Serial.println(F("\n===== Available RAM Configurations ====="));
  
  char buffer[50];
  for (int i = 0; i < NUM_CONFIGS; i++) {
    Serial.print(i + 1);
    Serial.print(F(". "));
    
    // Read name from PROGMEM
    strcpy_P(buffer, (char*)pgm_read_word(&(ram_names[i])));
    Serial.print(buffer);
    
    // Read config from PROGMEM
    RAMConfig config;
    memcpy_P(&config, &RAM_CONFIGS[i], sizeof(RAMConfig));
    
    Serial.print(F(" - "));
    Serial.print(config.size);
    Serial.print(F(" bytes ("));
    if (config.size >= 1024) {
      Serial.print(config.size / 1024);
      Serial.print(F("KB"));
    } else {
      Serial.print(config.size);
      Serial.print(F("B"));
    }
    Serial.print(F(") - "));
    
    // Read description from PROGMEM
    strcpy_P(buffer, (char*)pgm_read_word(&(ram_descriptions[i])));
    Serial.println(buffer);
  }
  Serial.println(F("=========================================="));
}

/*
 * Get user's RAM selection
 */
bool selectRAMConfiguration() {
  displayRAMOptions();
  
  Serial.print(F("\nSelect RAM configuration (1-"));
  Serial.print(NUM_CONFIGS);
  Serial.println(F("):"));
  
  // Wait for user input
  while (!Serial.available()) {
    delay(100);
  }
  
  String input = Serial.readStringUntil('\n');
  input.trim();
  
  int selection = input.toInt();
  
  if (selection >= 1 && selection <= NUM_CONFIGS) {
    if (selection == NUM_CONFIGS) { // Custom option
      Serial.println(F("Custom RAM configuration selected."));
      Serial.println(F("Enter RAM size in bytes (e.g., 8192):"));
      
      while (!Serial.available()) {
        delay(100);
      }
      
      String sizeInput = Serial.readStringUntil('\n');
      sizeInput.trim();
      long customSize = sizeInput.toInt();
      
      if (customSize > 0 && customSize <= 65536) {
        strcpy(currentName, "custom");
        currentRAM.size = customSize;
        currentRAM.maxAddress = customSize - 1;
        currentRAM.addressBits = 0;
        // Calculate address bits
        long temp = customSize - 1;
        while (temp > 0) {
          currentRAM.addressBits++;
          temp >>= 1;
        }
        
        Serial.print(F("Custom RAM: "));
        Serial.print(customSize);
        Serial.print(F(" bytes, "));
        Serial.print(currentRAM.addressBits);
        Serial.println(F(" address bits"));
        
        return true;
      } else {
        Serial.println(F("Invalid size! (1-65536 bytes)"));
        return false;
      }
    } else {
      // Read configuration from PROGMEM
      memcpy_P(&currentRAM, &RAM_CONFIGS[selection - 1], sizeof(RAMConfig));
      strcpy_P(currentName, (char*)pgm_read_word(&(ram_names[selection - 1])));
      
      Serial.print(F("Selected: "));
      Serial.print(currentName);
      Serial.print(F(" - "));
      Serial.print(currentRAM.size);
      Serial.print(F(" bytes"));
      
      return true;
    }
  } else {
    Serial.println(F("Invalid selection!"));
    return false;
  }
}

void printSummary() {
  Serial.println(F("===== SRAM Test Summary ====="));
  Serial.print(F("RAM: "));
  Serial.print(currentName);
  Serial.print(F(" ("));
  Serial.print(currentRAM.size);
  Serial.println(F(" bytes)"));
  Serial.println(F("-----------------------------"));
  Serial.print(F("Passed: "));
  Serial.println(firstTryPass);
  Serial.print(F("Failed: "));
  Serial.println(failCount);
  
  long total = firstTryPass + failCount;
  if (total > 0) {
    Serial.print(F("Rate: "));
    Serial.print((float)firstTryPass / total * 100.0, 1);
    Serial.println(F("%"));
  }
  
  if (failCount == 0) {
    Serial.println(F("*** ALL TESTS PASSED! ***"));
  } else {
    Serial.println(F("*** SOME TESTS FAILED! ***"));
  }
  Serial.println(F("============================="));
}

void setup() {
  // Initialize all pins to safe states first
  pinMode(SHIFT_DATA, OUTPUT);
  pinMode(SHIFT_CLK, OUTPUT);
  pinMode(SHIFT_LATCH, OUTPUT);
  pinMode(WRITE_EN, OUTPUT);
  
  // Set all control signals to safe states
  digitalWrite(SHIFT_DATA, LOW);
  digitalWrite(SHIFT_CLK, LOW);
  digitalWrite(SHIFT_LATCH, LOW);
  digitalWrite(WRITE_EN, HIGH);  // Disable writes initially
  
  // Initialize all data pins as inputs with no pullup
  for (int pin = EEPROM_D0; pin <= EEPROM_D7; pin++) {
    pinMode(pin, INPUT);
    digitalWrite(pin, LOW); // Disable internal pullup
  }

  Serial.begin(115200);
  delay(1000);
  
  Serial.println(F("===== SRAM Tester ====="));
  Serial.println(F("Initializing..."));
  
  // Clear shift registers
  for (int i = 0; i < 16; i++) {
    shiftOut(SHIFT_DATA, SHIFT_CLK, MSBFIRST, 0x00);
  }
  digitalWrite(SHIFT_LATCH, LOW);
  digitalWrite(SHIFT_LATCH, HIGH);
  digitalWrite(SHIFT_LATCH, LOW);
  
  delay(500);
  randomSeed(analogRead(A0));
  
  // Get RAM configuration from user
  bool configSelected = false;
  while (!configSelected) {
    configSelected = selectRAMConfiguration();
    if (!configSelected) {
      delay(1000); // Wait a bit before trying again
    }
  }
  
  // Test basic connectivity
  Serial.println(F("Testing connectivity..."));
  setAddress(0x0000, true);
  delay(10);
  byte testRead = readEEPROM(0x0000);
  Serial.print(F("Read 0x0000: 0x"));
  Serial.println(testRead, HEX);

  Serial.println(F("\n===== Test Start ====="));
  Serial.print(F("Testing "));
  Serial.print(currentName);
  Serial.print(F(" ("));
  Serial.print(currentRAM.size);
  Serial.println(F(" bytes)"));
  Serial.print(currentRAM.maxAddress, HEX);
  Serial.println(")");

  // Reset counters
  firstTryPass = 0;
  retryPass = 0;
  failCount = 0;

  // Test with different patterns - now with separated write/read phases
  fillAndVerifyPattern(0xFF); // Test all 1s
  fillAndVerifyPattern(0x00); // Test all 0s
  fillAndVerifyPattern(0xAA); // Test alternating pattern 10101010
  fillAndVerifyPattern(0x55); // Test alternating pattern 01010101
  randomTest();               // Random data test

  printSummary();

  Serial.println(F("===== Test Complete ====="));
  Serial.println(F("Send any char for new test."));
}

void loop() {
  // Check if user wants to test another configuration
  if (Serial.available()) {
    // Clear the input buffer
    while (Serial.available()) {
      Serial.read();
    }
    
    Serial.println(F("\n\n"));
    
    // Reset for new test
    bool configSelected = false;
    while (!configSelected) {
      configSelected = selectRAMConfiguration();
      if (!configSelected) {
        delay(1000);
      }
    }
    
    // Run tests with new configuration
    Serial.println(F("\n===== Test Start ====="));
    Serial.print(F("Testing "));
    Serial.print(currentName);
    Serial.print(F(" ("));
    Serial.print(currentRAM.size);
    Serial.println(F(" bytes)"));

    // Reset counters
    firstTryPass = 0;
    retryPass = 0;
    failCount = 0;

    // Run tests
    fillAndVerifyPattern(0xFF);
    fillAndVerifyPattern(0x00);
    fillAndVerifyPattern(0xAA);
    fillAndVerifyPattern(0x55);
    randomTest();

    printSummary();

    Serial.println(F("===== Test Complete ====="));
    Serial.println(F("Send any char for new test."));
  }
  
  delay(100);
}