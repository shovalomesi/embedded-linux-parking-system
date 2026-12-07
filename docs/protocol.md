# Parking System Communication Protocol

## 1. Overview

This document defines the planned communication protocol
between the parking system components.

Protocol version: 1.0
Status: Initial design

## 2. TCP Transport

- Transport protocol: TCP/IP.
- Message encoding: ASCII.
- Field separator: comma (,).
- Message terminator: newline (\n).
- Maximum message length: 128 bytes, including the terminator.
- The server supports multiple concurrent clients.
- TCP messages may arrive fragmented or combined.
- The receiver must buffer incoming data and extract complete messages.

## 3. Client Request Format

```
EVENT,CUSTOMER_ID,LATITUDE,LONGITUDE\n
```

| Field | Type | Description |
|---|---|---|
| EVENT | String | START or END |
| CUSTOMER_ID | uint32_t | Unique positive customer identifier |
| LATITUDE | Decimal | GPS latitude |
| LONGITUDE | Decimal | GPS longitude |

### 3.1 START Event

Starts a new parking session.

Example:

```
START,1001,31.2520,34.7915
```

The server validates the request, identifies the city,
retrieves the current parking rate, and records the start time.

### 3.2 END Event

Ends an existing parking session.

Example:

```
END,1001,31.2520,34.7915
```

The server identifies the active session using the customer ID,
calculates the parking duration and fee, and transfers the
completed transaction to the database process.

The END coordinates do not determine the billing city.
The city recorded during START is used for billing.

## 4. Server Response Format

### 4.1 Successful START

```
OK,START,CUSTOMER_ID\n
```

Example:

```
OK,START,1001
```

### 4.2 Successful END

```
OK,END,CUSTOMER_ID,DURATION_SECONDS,FEE_AGOROT\n
```

Example:

```
OK,END,1001,5400,750
```

This example represents 90 minutes of parking
at an hourly rate of 500 agorot (5 ILS).

### 4.3 Error Response

```
ERROR,ERROR_CODE\n
```

| Error Code | Description |
|---|---|
| INVALID_FORMAT | Invalid message structure |
| INVALID_EVENT | Unsupported event type |
| INVALID_CUSTOMER_ID | Invalid customer identifier |
| INVALID_COORDINATES | Invalid GPS coordinates |
| MESSAGE_TOO_LONG | Message exceeds the allowed length |
| UNKNOWN_CITY | Coordinates outside supported parking zones |
| PARKING_ALREADY_ACTIVE | Customer already has an active session |
| NO_ACTIVE_PARKING | Customer has no active session |
| INTERNAL_ERROR | Internal processing failure |

## 5. Input Validation

- Each request must contain exactly four fields.
- Event type must be START or END.
- Customer ID must be between 1 and 4294967295.
- Latitude must be between -90 and 90.
- Longitude must be between -180 and 180.
- Coordinates must be finite decimal numbers.
- Invalid or oversized messages must not modify parking state.

## 6. Parking Session Management

Each active parking session contains:

- Customer ID.
- Start latitude.
- Start longitude.
- City identifier.
- Start timestamp.
- Hourly parking rate at the start of the session.

A customer may have only one active parking session.

Duplicate START requests must not reset the start time.

An END request without an active session must be rejected.

Client disconnection does not automatically terminate
an active parking session.

Active sessions are initially maintained in server memory.
Recovery of active sessions after a server restart is not
included in the initial design.

## 7. City Identification

City identification is based on predefined geographic
bounding boxes.

The city configuration file will be:

```
config/cities.csv
```

Planned file format:

```
city_id,city_name,min_lat,max_lat,min_lon,max_lon
```

A location belongs to a city zone when both its latitude
and longitude are within the configured boundaries.

Overlapping city zones must be rejected during configuration loading.

Bounding boxes represent simulation zones rather than
exact municipal boundaries.

## 8. Parking Fee Calculation

- Parking duration is measured by the server in seconds.
- A monotonic clock is used for elapsed time measurement.
- Wall-clock timestamps are used for transaction records.
- Parking rates are represented in agorot per hour.
- Calculations use integer arithmetic.
- Intermediate calculations use checked 64-bit arithmetic.
- The final fee is rounded to the nearest agora.
- The rate recorded at START remains valid until END.

Formula:

```
fee_agorot = (duration_seconds * hourly_rate_agorot + 1800) / 3600
```

Example:

```
Duration: 5400 seconds
Hourly rate: 500 agorot
Total fee: 750 agorot (7.50 ILS)
```

## 9. Initial Simulation Rates

| City | Hourly Rate (ILS) | Hourly Rate (Agorot) |
|---|---:|---:|
| Beer Sheva | 5 | 500 |
| Tel Aviv | 12 | 1200 |
| Jerusalem | 8 | 800 |
| Haifa | 6 | 600 |
| Ashdod | 7 | 700 |

These rates are fictional and intended for testing only.

Parking rates will be stored separately from geographic
city configuration and managed through the database process.

## 10. Concurrency and Synchronization

The server must support multiple clients simultaneously.

Access to shared parking session data must be synchronized.

Shared memory communication between the server and
database process must prevent race conditions and
inconsistent data access.

## 11. Embedded Communication

The STM32 acts as a GPS emulator and generates
parking START and END events.

The BeagleBone Green receives events through I2C
and transfers them between its two processes using a pipe.

The TCP client process forwards events to the server.

The I2C message format and internal IPC structures
will be defined separately.

## 12. Database Integration

Completed parking transactions will be transferred
to the database process through shared memory.

SQLite will provide persistent transaction storage.

The transaction queue, acknowledgement mechanism,
database schema, and failure recovery policy will be
defined during the database integration stage.

## 13. Design Limitations

- Geographic zones are simplified bounding boxes.
- Parking rates are fictional simulation values.
- Parking events are generated by the STM32 emulator.
- Physical vehicle movement detection is not required.
- TCP request authentication and encryption are outside
  the initial simulation scope.
- Hardware integration and validation are pending.

## 14. Revision History

| Version | Description |
|---|---|
| 1.0 | Initial communication protocol design |
