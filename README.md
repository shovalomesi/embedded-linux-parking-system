# Embedded Linux Parking System

## Project Overview

An embedded parking management and billing system that integrates
Embedded Linux, STM32, TCP/IP communication, inter-process
communication (IPC), and SQLite.

The system is designed to receive parking start and end events,
identify parking locations, calculate parking fees, and store
customer transactions in a persistent database.

## Project Status

Under development.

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

- Ubuntu Linux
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
├── server/       # TCP server and parking management
├── database/     # SQLite database process
├── price_cli/    # Parking rate management utility
├── bbg/          # BeagleBone Green application
├── stm32/        # STM32 GPS emulator firmware
├── common/       # Shared interfaces and modules
├── config/       # System configuration files
├── scripts/      # Build and startup scripts
├── tests/        # Automated tests and simulations
├── docs/         # Technical documentation
├── logs/         # Runtime log files
├── data/         # Runtime database and data files
├── .gitignore
└── README.md
```

## Development Roadmap

- [x] Project directory initialization
- [x] Development environment setup
- [x] Project directory structure
- [x] Git ignore configuration
- [x] Git repository initialization
- [ ] Communication protocol design
- [ ] TCP server implementation
- [ ] Concurrent client management
- [ ] SQLite database implementation
- [ ] Shared memory and synchronization
- [ ] Price update CLI
- [ ] Server and database integration
- [ ] BeagleBone Green application
- [ ] STM32 GPS emulator
- [ ] Full system integration
- [ ] Automated testing
- [ ] Final documentation and validation

## Build and Run

Instructions will be added as the system components are implemented.

## Testing

Automated tests and integration tests will be developed alongside
the implementation.

## Hardware Validation

Hardware validation is pending.

## Author

Shoval Omesi
