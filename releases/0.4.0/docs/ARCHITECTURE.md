# AutoMindAI core architecture

## Application lifecycle

`Application` loads configuration, initializes the registered modules, waits for a stop request, and shuts modules down. The executable translates Ctrl+C / termination signals into a stop request.

## Module contract

Every module implements:
- `id()`: stable, non-empty identifier unique within the registry.
- `dependencies()`: IDs that must be initialized before this module. The default is an empty list.
- `initialize()`: performs startup and returns a structured result.
- `shutdown()`: releases resources and must not throw.

## Dependency resolution

The registry builds an ID index and performs depth-first topological ordering before initializing anything. A missing dependency returns `NotFound`; a cycle returns `InvalidArgument`. Independent modules retain registration-order traversal. If initialization fails, already initialized modules are shut down in reverse order. Normal shutdown uses the same reverse order.

## Safety and future extension points

The registry is not a security boundary. Future external modules must be validated and isolated before loading. ECU write operations, firmware updates, immobilizer-related functions, and vehicle coding must have explicit authorization, confirmation, backups, and recoverable workflows. AI-generated changes must not be applied directly to executable code or calibration data without validation and user approval.
