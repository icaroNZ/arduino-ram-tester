# Arduino SRAM Tester

A comprehensive Arduino-based SRAM testing tool that can test various sizes of static RAM chips from 2KB to 64KB with detailed diagnostics and retry mechanisms.

## Features

- **Multiple RAM Sizes**: Supports 2KB, 8KB, 16KB, 32KB, 64KB, and custom sizes
- **Comprehensive Testing**: Tests with fixed patterns (0x00, 0xFF, 0xAA, 0x55) and random data
- **Data Persistence Testing**: Separate write and read phases to detect retention issues
- **Retry Mechanism**: Automatic retry with longer pulse widths for marginal cells
- **Detailed Diagnostics**: Bit-level error reporting and success rate statistics
- **Interactive Menu**: Command-line interface for selecting different RAM configurations
- **Memory Efficient**: Optimized for Arduino Uno with PROGMEM usage

## Supported RAM Types

| Size | Common Part Numbers | Description |
|------|-------------------|-------------|
| 2KB  | 6116, HM6116 | 2048 bytes, 11 address bits |
| 8KB  | 6264, 6265, HM6264, HM6265 | 8192 bytes, 13 address bits |
| 16KB | 628128 | 16384 bytes, 14 address bits |
| 32KB | 62256, 61256, HM62256, 514256 | 32768 bytes, 15 address bits |
| 64KB | 628512 | 65536 bytes, 16 address bits |

## Hardware Requirements

### Components
- Arduino Uno (or compatible)
- 2x SN74HC595 8-bit shift registers (for address generation)
- SRAM chip to test
- Breadboard and jumper wires
- Pull-up/pull-down resistors (optional, for signal conditioning)

### Circuit Diagram

```
Arduino Uno Connections:
┌─────────────────┐
│    Arduino Uno  │
│                 │
│  D2 ────────────┼──── SHIFT_DATA (to first 74HC595 SER pin)
│  D3 ────────────┼──── SHIFT_CLK  (to both 74HC595 SRCLK pins)
│  D4 ────────────┼──── SHIFT_LATCH(to both 74HC595 RCLK pins)
│  D5 ────────────┼──── SRAM D0
│  D6 ────────────┼──── SRAM D1
│  D7 ────────────┼──── SRAM D2
│  D8 ────────────┼──── SRAM D3
│  D9 ────────────┼──── SRAM D4
│  D10 ───────────┼──── SRAM D5
│  D11 ───────────┼──── SRAM D6
│  D12 ───────────┼──── SRAM D7
│  D13 ───────────┼──── SRAM /WE (Write Enable)
│  GND ───────────┼──── Common Ground
│  5V ────────────┼──── +5V Power
└─────────────────┘
```

### Shift Register Address Generation

```
Address Generation Circuit:
                    ┌─────────────────┐
    SHIFT_DATA ────►│ 74HC595 #1      │
    SHIFT_CLK  ────►│ (High Address)  │
    SHIFT_LATCH ───►│                 │
                    │ QA ─────────────┼──── A8
                    │ QB ─────────────┼──── A9
                    │ QC ─────────────┼──── A10
                    │ QD ─────────────┼──── A11
                    │ QE ─────────────┼──── A12
                    │ QF ─────────────┼──── A13
                    │ QG ─────────────┼──── A14
                    │ QH ─────────────┼──── A15 or /OE control
                    └─────┬───────────┘
                          │ QH' (serial out)
                          ▼
                    ┌─────────────────┐
                    │ 74HC595 #2      │
                    │ (Low Address)   │
                    │                 │
                    │ QA ─────────────┼──── A0
                    │ QB ─────────────┼──── A1
                    │ QC ─────────────┼──── A2
                    │ QD ─────────────┼──── A3
                    │ QE ─────────────┼──── A4
                    │ QF ─────────────┼──── A5
                    │ QG ─────────────┼──── A6
                    │ QH ─────────────┼──── A7
                    └─────────────────┘
```

### SRAM Connections

```
Typical SRAM Pinout (DIP-28 package):
         ┌─────────────────────────┐
    A14 ─│1                     28│─ Vcc (+5V)
    A12 ─│2                     27│─ /WE (Write Enable) ← Arduino D13
     A7 ─│3                     26│─ A13
     A6 ─│4                     25│─ A8
     A5 ─│5                     24│─ A9
     A4 ─│6                     23│─ A11
     A3 ─│7                     22│─ /OE (Output Enable) ← From shift register
     A2 ─│8                     21│─ A10
     A1 ─│9                     20│─ /CE (Chip Enable) ← Tie to GND
     A0 ─│10                    19│─ D7 ← Arduino D12
     D0 ─│11                    18│─ D6 ← Arduino D11
     D1 ─│12                    17│─ D5 ← Arduino D10
     D2 ─│13                    16│─ D4 ← Arduino D9
    GND ─│14                    15│─ D3 ← Arduino D8
         └─────────────────────────┘
```

## Pin Assignments

| Arduino Pin | Function | Connection |
|-------------|----------|------------|
| D2 | SHIFT_DATA | SER pin of first 74HC595 |
| D3 | SHIFT_CLK | SRCLK of both 74HC595 |
| D4 | SHIFT_LATCH | RCLK of both 74HC595 |
| D5-D12 | SRAM_D0-D7 | SRAM data bus |
| D13 | WRITE_EN | SRAM /WE pin |
| GND | Ground | Common ground |
| 5V | Power | +5V to SRAM and shift registers |

## How It Works

### 1. Address Generation
- Uses two daisy-chained 74HC595 shift registers to generate 16-bit addresses
- Arduino shifts out address bits serially, then latches them to the address bus
- MSB of the high address byte controls SRAM /OE (Output Enable)

### 2. Testing Phases

#### **Pattern Tests**
1. **Write Phase**: Fill entire RAM with test pattern (0x00, 0xFF, 0xAA, 0x55)
2. **Retention Delay**: Brief pause to test data persistence
3. **Read Phase**: Verify every address contains expected pattern

#### **Random Test**
1. **Generate**: Create random data in small chunks (256 bytes)
2. **Write**: Store random data to SRAM
3. **Verify**: Read back and compare with original data
4. **Repeat**: Test entire memory in chunks to manage Arduino RAM usage

### 3. Error Detection
- **Bit-level diagnostics**: Shows which individual bits are failing
- **Retry mechanism**: Attempts longer write pulses for marginal cells
- **Statistics tracking**: Success rates and failure counts

## Usage Instructions

### 1. Hardware Setup
1. Connect Arduino to the shift registers and SRAM as shown in circuit diagram
2. Ensure all power and ground connections are secure
3. Verify SRAM is properly seated and oriented correctly

### 2. Software Operation
1. Upload the code to your Arduino
2. Open Serial Monitor at 115200 baud
3. Select your RAM type from the menu:
   ```
   ===== Available RAM Configurations =====
   1. 2KB - 2048 bytes (2KB) - 2KB SRAM (6116, HM6116, etc.)
   2. 8KB - 8192 bytes (8KB) - 8KB SRAM (6264, 6265, HM6264, HM6265, etc.)
   3. 16KB - 16384 bytes (16KB) - 16KB SRAM (628128, etc.)
   4. 32KB - 32768 bytes (32KB) - 32KB SRAM (62256, 61256, HM62256, 514256, etc.)
   5. 64KB - 65536 bytes (64KB) - 64KB SRAM (628512, etc.)
   6. custom - Custom size
   ==========================================
   ```
4. Enter the number corresponding to your RAM size
5. Watch the test progress and results

### 3. Interpreting Results
```
===== SRAM Test Summary =====
RAM: 8KB (8192 bytes)
-----------------------------
Passed: 32768
Failed: 0
Rate: 100.0%
*** ALL TESTS PASSED! ***
=============================
```

- **Passed**: Number of successful read/write operations
- **Failed**: Number of failed operations with detailed error locations
- **Rate**: Overall success percentage
- **Bit differences**: Shows which data bits are problematic

## Test Patterns Explained

| Pattern | Binary | Purpose |
|---------|--------|---------|
| 0x00 | 00000000 | Tests all bits can be written to 0 |
| 0xFF | 11111111 | Tests all bits can be written to 1 |
| 0xAA | 10101010 | Tests alternating bit pattern, detects adjacent cell interference |
| 0x55 | 01010101 | Complementary alternating pattern |
| Random | Various | Tests complex data patterns and addressing |

## Troubleshooting

### Common Issues

**"All tests failed" or consistent errors:**
- Check power connections (5V and GND)
- Verify SRAM orientation and seating
- Check address and data line connections
- Ensure /WE timing is correct

**"Some tests failed" with bit-specific errors:**
- May indicate marginal SRAM cells
- Try different SRAM chip
- Check for loose connections on specific data lines

**"No response" or garbled output:**
- Verify serial monitor baud rate (115200)
- Check Arduino USB connection
- Ensure code uploaded successfully

### Signal Integrity
- Use short, direct connections when possible
- Add 0.1µF bypass capacitors near power pins
- Consider pull-up resistors on control lines if experiencing noise

## Advanced Features

### Retry Mechanism
The tester automatically retries failed writes with longer pulse widths:
- 1st attempt: 10µs pulse
- 2nd attempt: 20µs pulse  
- 3rd attempt: 30µs pulse

### Memory Management
For large RAMs, the random test uses small chunks (256 bytes) to avoid exhausting Arduino's limited RAM.

### PROGMEM Optimization
All configuration strings are stored in program memory (FLASH) rather than RAM to maximize available dynamic memory.

## Extending the Tester

### Adding New RAM Sizes
Modify the `RAM_CONFIGS` array to add support for different memory sizes:

```cpp
const RAMConfig RAM_CONFIGS[] PROGMEM = {
  {size_in_bytes, max_address, address_bits},
  // ... existing entries
};
```

### Customizing Test Patterns
Add new test patterns in the `setup()` function:
```cpp
fillAndVerifyPattern(0x33); // Custom pattern
```

## Safety Notes
- Ensure correct power supply voltage (5V for most SRAMs)
- Verify pinout matches your specific SRAM part number
- Static electricity can damage SRAM - use proper ESD precautions
- Double-check connections before applying power

## License
This project is provided as-is for educational and testing purposes. Feel free to modify and distribute according to your needs.