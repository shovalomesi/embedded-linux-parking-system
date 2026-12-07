# Embedded Linux Parking System

## Project Overview

An embedded parking management and billing system that integrates
Embedded Linux, STM32, TCP/IP communication, inter-process
communication (IPC), and SQLite.

The system is designed to receive parking start and end events,
identify parking locations, calculate parking fees, and store
customer transactions in a persistent database.

## Project Status

**Under active development — Stage 2 completed.**

The development environment, communication protocol, protocol parser,
geographic city resolver, and parking fee calculator have been implemented.

### Current Validation Results

| Test Suite | Standard Tests | Sanitizer Tests |
|---|---:|---:|
| Protocol Parser | 52/52 | 52/52 |
| City Resolver | 55/55 | 55/55 |
| Parking Fee Calculator | 37/37 | 37/37 |
| C/C++ Integration | 16/16 | 16/16 |
| **Total** | **160/160** | **160/160** |

All 160 test cases passed in both standard and sanitizer-enabled builds,
with no reported sanitizer errors.

## Planned System Architecture

```mermaid
flowchart TD
    STM32["STM32 - GPS Emulator"]
    I2C["BBG - I2C Process"]
    CLIENT["BBG - TCP Client Process"]
    SERVER["TCP Server - C++"]
    SHM["Shared Memory"]
    DB["Database Process - C++"]
    SQLITE[("SQLite Database")]
    CLI["Price Update CLI - C"]

    STM32 -->|I2C| I2C
    I2C -->|IPC Pipe| CLIENT
    CLIENT -->|TCP/IP| SERVER
    SERVER <--> SHM
    SHM <--> DB
    DB <--> SQLITE
    CLI -->|File and Signal| DB
```

## System Components

| Component | Language | Responsibility |
|---|---|---|
| TCP Server | C++ | Client communication and parking fee calculation |
| Database Process | C++ | SQLite management and transaction storage |
| Price Update CLI | C | Parking rate management |
| BeagleBone Green | C | I2C communication, IPC and TCP client |
| STM32 | C | GPS data emulation |
| Common Modules | C/C++ | Shared interfaces and communication protocol |

## Implemented Modules

### Protocol Parser — C

- Parses ASCII-based parking START and END messages.
- Validates customer identifiers and geographic coordinates.
- Enforces message length and field count restrictions.
- Rejects malformed messages and unsupported events.
- Provides standardized protocol error codes.
- Preserves output data when parsing fails.
- Uses fixed-size buffers without dynamic memory allocation.
- Supports integration with C++ through C linkage.

Source files:

- `common/include/protocol.h`
- `common/include/protocol_parser.h`
- `common/src/protocol_parser.c`

### City Resolver — C++

- Loads geographic city zones from a CSV configuration file.
- Resolves GPS coordinates using rectangular geographic boundaries.
- Validates city identifiers, names, and coordinate ranges.
- Rejects duplicate identifiers and overlapping geographic zones.
- Preserves the previous configuration when loading fails.
- Handles invalid coordinates and unknown locations.

Source files:

- `server/include/city_resolver.hpp`
- `server/src/city_resolver.cpp`

### Parking Fee Calculator — C++

- Calculates parking fees proportionally to elapsed seconds.
- Uses integer arithmetic with monetary values stored in agorot.
- Rounds fees to the nearest agora, with half values rounded up.
- Supports zero-duration sessions and free parking.
- Prevents unsigned integer overflow during multiplication and addition.
- Returns an explicit failure result when the fee exceeds the supported range.

Source files:

- `server/include/parking_fee.hpp`
- `server/src/parking_fee.cpp`

## Communication Protocol

The application protocol uses newline-terminated ASCII messages.

### Request Format

```text
EVENT,CUSTOMER_ID,LATITUDE,LONGITUDE\n
```

Example START request:

```text
START,1001,31.2520,34.7915
```

Example END request:

```text
END,1001,31.2520,34.7915
```

### Planned Server Responses

Successful START:

```text
OK,START,1001
```

Successful END:

```text
OK,END,1001,5400,750
```

The END response contains the customer ID, parking duration in
seconds, and calculated fee in agorot.

Example error response:

```text
ERROR,INVALID_CUSTOMER_ID
```

Each request and response is terminated by a newline character.

For the complete protocol specification, see
[Protocol Documentation](docs/protocol.md).

## Geographic Configuration and Parking Rates

Geographic zones are defined in `config/cities.csv`.

Initial demonstration rates are defined in `config/prices.csv`.

| City ID | City | Hourly Rate (ILS) | Hourly Rate (Agorot) |
|---:|---|---:|---:|
| 1 | Beer Sheva | 5.00 | 500 |
| 2 | Tel Aviv | 12.00 | 1200 |
| 3 | Jerusalem | 8.00 | 800 |
| 4 | Haifa | 6.00 | 600 |
| 5 | Ashdod | 7.00 | 700 |

The geographic zones are simplified simulation boundaries,
not official municipal boundaries.

The rates are demonstration values and do not represent
official municipal parking tariffs.

Dynamic rate loading and database synchronization will be
implemented in later development stages.

## Parking Fee Calculation

Parking fees are calculated using integer arithmetic:

```text
fee_agorot = (duration_seconds * hourly_rate_agorot + 1800) / 3600
```

The formula uses integer division to round the result to
the nearest agora.

The implementation splits the duration into complete hours
and remaining seconds to avoid unnecessary intermediate overflow.

Example:

```text
City:             Beer Sheva
Hourly rate:      500 agorot
Parking duration: 5400 seconds
Calculated fee:   750 agorot (7.50 ILS)
```

## Planned Features

- TCP communication with multiple clients.
- Parking START and END event processing.
- Location-based parking fee calculation.
- Persistent transaction storage using SQLite.
- Inter-process communication using shared memory and pipes.
- Process and thread synchronization using mutexes and semaphores.
- Dynamic parking rate updates.
- Signal handling and graceful shutdown.
- I2C communication between STM32 and BeagleBone Green.
- Automatic startup of the embedded application.
- External configuration files.
- Timestamped logging and error handling.
- Automated testing and Doxygen documentation.

## Development Environment

- Ubuntu Linux 24.04
- C11
- C++17
- GCC 13.2.0
- G++ 13.2.0
- GNU Make 4.3
- Git 2.43.0
- Python 3.12.3
- SQLite 3.45.1
- Doxygen 1.9.8
- Graphviz 2.43.0

## Project Structure

```text
.
├── server/
│   ├── include/
│   │   ├── city_resolver.hpp
│   │   └── parking_fee.hpp
│   └── src/
│       ├── city_resolver.cpp
│       └── parking_fee.cpp
├── database/
├── price_cli/
├── bbg/
├── stm32/
├── common/
│   ├── include/
│   │   ├── protocol.h
│   │   └── protocol_parser.h
│   └── src/
│       └── protocol_parser.c
├── config/
│   ├── cities.csv
│   └── prices.csv
├── scripts/
├── tests/
│   ├── test_protocol_parser.c
│   ├── test_city_resolver.cpp
│   ├── test_parking_fee.cpp
│   └── test_protocol_integration.cpp
├── docs/
│   └── protocol.md
├── logs/
├── data/
├── .gitignore
└── README.md
```

## Development Roadmap

- [x] Project directory initialization
- [x] Development environment setup
- [x] Project directory structure
- [x] Git ignore configuration
- [x] Git repository initialization
- [x] Communication protocol design
- [x] Protocol parser implementation
- [x] Geographic configuration and city resolver
- [x] Integer-based parking fee calculator
- [x] Initial unit testing
- [x] C/C++ interoperability and module integration testing
- [x] Initial sanitizer validation
- [ ] TCP server implementation
- [ ] Concurrent client management
- [ ] Parking session management
- [ ] SQLite database implementation
- [ ] Shared memory and synchronization
- [ ] Price update CLI
- [ ] Server and database integration
- [ ] BeagleBone Green application
- [ ] STM32 GPS emulator
- [ ] Full system integration
- [ ] Final automated regression testing
- [ ] Final documentation and validation

## Build and Run

Run the following commands from the project root directory.

### Create Build Directory

```bash
mkdir -p build
```

### Compile Common and Server Modules

```bash
gcc -std=c11 -Wall -Wextra -Wpedantic -Werror \
    -Icommon/include \
    -c common/src/protocol_parser.c \
    -o build/protocol_parser.o
```

```bash
g++ -std=c++17 -Wall -Wextra -Wpedantic -Werror \
    -Iserver/include -Icommon/include \
    -c server/src/city_resolver.cpp \
    -o build/city_resolver.o
```

```bash
g++ -std=c++17 -Wall -Wextra -Wpedantic -Werror \
    -Iserver/include -Icommon/include \
    -c server/src/parking_fee.cpp \
    -o build/parking_fee.o
```

### Build Protocol Parser Tests

```bash
gcc -std=c11 -Wall -Wextra -Wpedantic -Werror \
    -Icommon/include \
    tests/test_protocol_parser.c \
    build/protocol_parser.o \
    -lm -o build/test_protocol_parser
```

### Build City Resolver Tests

```bash
g++ -std=c++17 -Wall -Wextra -Wpedantic -Werror \
    -Iserver/include -Icommon/include \
    tests/test_city_resolver.cpp \
    build/city_resolver.o \
    -o build/test_city_resolver
```

### Build Parking Fee Calculator Tests

```bash
g++ -std=c++17 -Wall -Wextra -Wpedantic -Werror \
    -Iserver/include -Icommon/include \
    tests/test_parking_fee.cpp \
    build/parking_fee.o \
    -o build/test_parking_fee
```

### Build C/C++ Integration Tests

```bash
g++ -std=c++17 -Wall -Wextra -Wpedantic -Werror \
    -Iserver/include -Icommon/include \
    tests/test_protocol_integration.cpp \
    build/protocol_parser.o \
    build/city_resolver.o \
    build/parking_fee.o \
    -lm -o build/test_protocol_integration
```

### Run All Tests

```bash
./build/test_protocol_parser &&
./build/test_city_resolver &&
./build/test_parking_fee &&
./build/test_protocol_integration
```

Expected result:

```text
Protocol Parser:        52/52 passed
City Resolver:          55/55 passed
Parking Fee Calculator: 37/37 passed
C/C++ Integration:      16/16 passed

Total:                 160/160 passed
```

The full system build and startup instructions will be added
as the remaining components are implemented.

## Testing and Code Quality

The current test suites cover:

- Valid and malformed protocol messages.
- Customer ID and coordinate boundary conditions.
- Message length restrictions.
- Invalid and overlapping geographic configurations.
- Configuration reload behavior.
- Monetary rounding and fee calculation.
- Integer overflow prevention.
- C/C++ interoperability.
- Integration between the parser, city resolver, and fee calculator.

All current modules are compiled using strict compiler flags:

```text
-Wall -Wextra -Wpedantic -Werror
```

The four test suites were also compiled and executed with:

```text
-g -O1 -fno-omit-frame-pointer
-fsanitize=address,undefined
```

Runtime sanitizer options:

```text
ASAN_OPTIONS=detect_leaks=1:halt_on_error=1
UBSAN_OPTIONS=halt_on_error=1
```

Validation results:

| Validation | Result |
|---|---|
| Strict compilation | Passed |
| Unit tests | 144/144 passed |
| Integration tests | 16/16 passed |
| AddressSanitizer | No errors reported |
| UndefinedBehaviorSanitizer | No errors reported |
| LeakSanitizer | No leaks reported |
| C/C++ interoperability | Passed |

All sanitizer-enabled test programs completed with exit code 0.

These results apply to the implemented modules and exercised
test paths, not to the complete planned system.

## Current Limitations

- TCP networking and concurrent client management are not yet implemented.
- Parking session tracking and real elapsed-time measurement are pending.
- Geographic zones and parking rates are demonstration data.
- The integration tests use simulated durations and predefined rates.
- The protocol parser assumes the C numeric locale.
- Dynamic price loading and database synchronization are pending.
- SQLite persistence and shared memory communication are pending.
- Hardware communication has not yet been validated.

## Hardware Validation

Hardware validation is pending.

Target hardware:

- STM32 NUCLEO-F756ZG
- BeagleBone Green

I2C communication, Ethernet connectivity, and end-to-end hardware
integration will be validated in later development stages.

## Author

Shoval Omesi
