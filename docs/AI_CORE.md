# Universal AI core — first implementation

## Scope
This milestone adds a provider-neutral conversation layer. It contains no automotive logic and has no dependency on a model vendor, network API, or inference runtime.

## Contracts
- `IModelProvider` is the adapter boundary for cloud models, local inference servers, and future on-device runtimes.
- `ChatMessage` uses neutral System/User/Assistant roles.
- `ConversationEngine` owns one conversation, adds the system prompt, passes bounded context to the provider, and stores successful turns.
- Provider errors and exceptions are returned as failed results. Failed turns are removed from history.
- History is bounded by a configurable message count. Calls to send, reset, and history are synchronized.
- `AgentOrchestrator` routes a task to a registered specialist through the `IAgent` contract and a thread-safe `AgentRegistry`.

## Reliability and security
- API credentials do not belong in this layer.
- Provider implementations must keep secrets outside source control and enforce network timeouts.
- Model output is untrusted text; it is not executed as code or applied to external systems.
- Agent output is also untrusted data. Missing handlers fail closed; exceptions are converted to failed results.
- Agent plans may list QA reviewers, but a reviewer is not considered to have reviewed a result until a separate review operation actually runs.
- ECU write/erase, arbitrary shell execution, file deletion and GitHub publication are not capabilities of the orchestrator.
- This layer does not train model weights. Persistent memory, retrieval, tool permissions, multi-agent review, speech, and avatar integrations are separate components.

## Limitations
The first multi-agent milestone provides the coordinator contract, deterministic keyword routing, registry, dispatch and unit tests. It does not yet include concrete specialist implementations, model-based routing, parallel execution, a persistent task queue, real QA review, or direct tool access. These are subsequent milestones.
