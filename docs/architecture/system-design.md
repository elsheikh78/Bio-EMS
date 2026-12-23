# BIO-EMS Enterprise Monitoring System

> **Direct-only supersedes this acquisition design.** This document records original decisions and/or future integrations. Industrial interfaces described here are not implemented by the Direct-only ESP32-S3 candidate. The updated acquisition path does not retire unrelated future R&D. Use the [current Direct-16 guide](../current/DIRECT-16-DS18B20.md).

> Documentation review: 2026-10-28. Retained specification/policy; requirements are not proof of implementation. [Current implementation guide](<../current/SOFTWARE-ARCHITECTURE.md>) describes the reviewed source baseline; [Project state](<../../PROJECT_STATE.md>) controls current status. [Original pre-audit document](<../archive/2026-10-28-pre-audit/docs/architecture/system-design.md>) preserves the unmodified earlier text. Claims below retain their original evidence date and do not establish current deployment or acceptance.


## Source reconciliation — 30 September 2026

The legacy `Version: 1.0` below is a document revision, not the current product version (`VERSION`: `0.20.0`). Current source uses Express/React, SQLite configuration/operations, InfluxDB telemetry, MQTT ingestion and REST/SSE browser updates. Installation Builder and provisioning form separate logical/physical stages. MAIN-16/SIM-D4 transport remains a bench integration gap. `PROJECT_STATE.md` controls current implementation status.

Version: 1.0

---

# System Overview

BIO-EMS is an enterprise environmental monitoring system designed for:

- Pharmaceutical Warehouses
- Cold Rooms
- Freezers
- Hospitals
- Blood Banks
- Laboratories
- Clean Rooms
- Industrial Facilities

The system monitors environmental conditions using BIO-EMS Devices over MQTT.

The first supported device family is ESP32-based Zone Controllers.

---

# Technology Stack

## Backend

- Node.js
- TypeScript
- Express

## Communication

- MQTT
- Mosquitto

## Databases

### SQLite

Configuration Database

Stores:

- Users
- Sites
- Assets
- Devices
- Alarm Rules
- Notification Settings
- System Settings

### InfluxDB

Time-Series Database

Stores:

- Telemetry
- Historical Data
- Events
- Trends

---

# System Architecture

```text
Sensors
    │
    ▼
Zone Controller (Physical Hardware)
    │
    ▼
Device (Firmware Identity)
    │
    ▼
MQTT Broker
    │
    ▼
Backend
    │
    ├── Telemetry Service
    ├── Alarm Engine
    ├── Notification Engine
    ├── SQLite
    └── InfluxDB
```

---

# Folder Structure

```text
backend/
src/
database/
docs/
testing/
```

---

# SQLite Responsibilities

Configuration Database

Stores:

- Sites
- Assets
- Devices
- Users
- Alarm Rules
- Notification Settings
- System Settings

---

# InfluxDB Responsibilities

Time-Series Database

Stores:

- Temperature
- Humidity
- Battery
- Signal
- Door Status
- Historical Measurements

---

# Core Layers

```text
REST API
    │
    ▼
Controller
    │
    ▼
Service
    │
    ▼
Repository
    │
    ▼
SQLite


MQTT
    │
    ▼
Telemetry Handler
    │
    ▼
Telemetry Service
    │
    ├── InfluxDB
    ├── Alarm Engine
    └── Notification Engine
```

---

# Core Entities

- Site
- Asset
- Device
- Device Channel
- Sensor
- Monitoring Point
- User
- Alarm Rule
- Notification

---

# Monitoring Architecture

```text
Site
├── Assets
│      └── Monitoring Points
│              └── Sensors
└── Devices
       └── Device Channels
```

---

# Telemetry Flow

```text
Sensors
    │
    ▼
Zone Controller
    │
    ▼
Device
    │
    ▼
MQTT
    │
    ▼
Telemetry Handler
    │
    ▼
Telemetry Service
    ├── InfluxDB
    ├── Alarm Engine
    └── Notification Engine
```

---

# Project Principles

1. No Controller accesses the Database directly.
2. MQTT never writes directly to a Database.
3. Business Logic belongs to Services.
4. SQLite stores configuration data.
5. InfluxDB stores time-series data.
6. Every feature must expose a REST API.
7. Every package must be tested before commit.

---

End of Document
