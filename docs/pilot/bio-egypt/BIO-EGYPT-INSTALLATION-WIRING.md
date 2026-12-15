# BIO EGYPT Pilot — Installation and Wiring Requirements

> **Direct-only supersedes this acquisition design.** Historical topology and bench evidence only. Do not use retired wiring, module addresses, BOM or flash instructions for the Direct-only candidate. Use the [current Direct-16 guide](../../current/DIRECT-16-DS18B20.md).

> Documentation review: 2026-10-28. Retained specification/policy; requirements are not proof of implementation. [Current implementation guide](<../../current/QUALIFICATION-AND-ACCEPTANCE.md>) describes the reviewed source baseline; [Project state](<../../../PROJECT_STATE.md>) controls current status. [Original pre-audit document](<../../archive/2026-10-28-pre-audit/docs/pilot/bio-egypt/BIO-EGYPT-INSTALLATION-WIRING.md>) preserves the unmodified earlier text. Claims below retain their original evidence date and do not establish current deployment or acceptance.


## Pre-installation survey

Record and approve for each Site:

- marked-up floor plan and controlled area names;
- proposed controller location and access/maintenance clearance;
- mains supply, protective device, earthing, and backup-power availability;
- Ethernet/Wi-Fi availability, signal evidence, firewall/DNS/NTP constraints, and
  4G/SIM coverage assumptions;
- every Sensor route, measured cable length, containment, penetration, and fire/IP
  sealing requirement;
- environmental conditions at controller, junction, and Sensor locations;
- customer restrictions on drilling, shutdown, hygiene, and work permits.

## Controller-placement baseline

As of 24 September 2026 the planning baseline is modular. El Manial uses one BIO-EMS Site Controller for the first Pilot design; CPC / 6th of October may use multiple Site Controllers for fault-domain separation after its detailed layout is completed. RTD channels terminate at local SIM-T2/SIM-T4 modules rather than directly at the Site Controller. Final controller/SIM mounting locations remain survey/design evidence.

The controller must be accessible to authorized maintenance personnel, protected
from condensation and unauthorized operation, and outside controlled cold space
unless its approved enclosure and hardware specification explicitly permit otherwise.

## Sensor and cable installation

- Current new-hardware baseline: PT100 3-wire probe assemblies connected to local SIM-T2/SIM-T4 RTD interface modules.
- 24 VDC is the field-power backbone; each SC/SIM/COM-CELL device performs local low-voltage conversion.
- RS485 is the field-bus physical layer between Site Controller and SIM modules. Trunk/daisy-chain routing is the baseline; uncontrolled star wiring is not approved by default.
- Do not freeze conductor size, cable part number, maximum run, termination/shielding detail, or enclosure/IP rating from this document; record them from the released electrical design and field survey before work starts.
- Segregate extra-low-voltage Sensor wiring from mains and interference sources in
  accordance with the approved electrical design and local rules.
- Use suitable containment, glands, strain relief, drip loops, and sealed penetrations
  for the environment.
- Avoid inaccessible concealed joints. Any permitted joint must be documented,
  protected, and serviceable.
- Label both cable ends and the Sensor using the exact Map ID.
- Record as-built route and measured length; do not copy planned values as installed
  evidence.
- Do not place probes where stock, cleaning, doors, airflow, or maintenance can damage
  them or create a known unrepresentative reading.

## Network and time

- Primary fixed-site communication is wired Ethernet where available. Wi-Fi is retained as service/fallback capability rather than the preferred permanent path.
- MQTT endpoint, TLS/security settings, DNS, outbound firewall rules, and credentials
  are deployment-controlled values and must not be committed to the repository.
- Confirm authoritative time synchronization before timestamp acceptance testing.
- 4G/SMS is provided through the independent BIO-EMS COM-CELL gateway for the modular hardware direction. Provider/SIM selection, recipients, credit, signal level, antenna position, carrier bands and regulatory ownership remain commissioning/design gates.

## Installation evidence

The installer must return:

- approved survey and floor-plan revision;
- controller/panel label, serial, supply, protection, and location photographs;
- Sensor/channel/serial schedule;
- cable route and measured-length schedule;
- termination and continuity results required by the released hardware procedure;
- penetration/fire/IP sealing photographs;
- deviations, rework, and final as-built drawing;
- installer and customer witness names, signatures, and dates.
