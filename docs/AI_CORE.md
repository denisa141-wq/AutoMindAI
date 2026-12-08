# Universal AI core — first implementation

## Scope
This milestone adds a provider-neutral conversation layer. It contains no automotive logic and has no dependency on a model vendor, network API, or inference runtime.

## Contracts
- `IModelProvider` is the adapter boundary for cloud models, local inference servers, and future on-device runtimes.
- `ChatMessage` uses neutral System/User/Assistant roles.
- `ConversationEngine` owns one conversation, adds the system prompt, passes bounded context to the provider, and stores successful turns.
- Provider errors and exceptions are returned as failed results. Failed turns are removed from history.
- History is bounded by a configurable message count. Calls to send, reset, and history are synchronized.

## Reliability and security
- API credentials do not belong in this layer.
- Provider implementations must keep secrets outside source control and enforce network timeouts.
- Model output is untrusted text; it is not executed as code or applied to external systems.
- This layer does not train model weights. Persistent memory, retrieval, tool permissions, multi-agent review, and controlled learning are separate components.

## Limitations
This is the conversation orchestration foundation, not a complete AI system. No concrete cloud/local provider, persistent memory, retrieval index, tool execution, multi-agent scheduler, speech, or avatar is included yet.


## Multi-agent orchestration foundation

The optional `AgentOrchestrator` adds provider-neutral agent contracts, a thread-safe registry, deterministic keyword-based planning, and fail-closed dispatch. It is not yet wired into `ConversationEngine` or the desktop UI. Specialist handlers, model-based routing, actual QA review, scheduling, and tool execution remain future stages. See `docs/agents.md`.
