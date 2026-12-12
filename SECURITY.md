# Security & Safety Boundary

## Public vs. restricted

This repository is the **public** build. It contains:

- QNX IPC and resource-manager examples
- Generic observation and track schemas
- Health supervision and fault injection
- Generic tracking and synthetic sensor generators
- Timing instrumentation and benchmark scripts
- Confidence propagation and stale-data handling
- Security-policy examples and mission profiles

It deliberately does **not** contain:

- Classified or export-controlled datasets
- Real operational sensor placements or ranges
- Validated adversary-specific signatures
- Rules of engagement or operational vulnerabilities
- Weapon-to-track, fire-control, or effector logic
- Counter-countermeasure details or sensitive thresholds
- Restricted deployment topology or model weights

## Safety boundary

AegisRT is **operator decision support with a documented handoff only**. The public
build excludes weapon assignment, fire control, terminal guidance, effector selection,
and autonomous engagement. Tracks produce coordinates, confidence, provenance, and
review priority for a human operator; they do not actuate.

## Rotor-Quantum

The grid-search technique is inspired by
[Rotor-Quantum](https://github.com/Protocol-X-01/Rotor-Quantum) (GPL-3.0). That engine
is **not** included here: it is more powerful and sensitive than a perception stack
needs, and its license is incompatible with this Apache-2.0 project. No Rotor-Quantum
code, weights, or data are present in this repository.

## Reporting

Report security issues privately via the maintainer's contact in `CONTRIBUTING.md`;
do not open public issues for vulnerabilities.
