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

## OpenAI-compatible provider adapter
- OpenAICompatibleProvider implements the existing IModelProvider contract and builds Chat Completions-compatible JSON requests.
- The API base URL, model, API key, and timeout are supplied through OpenAICompatibleSettings; credentials must be loaded from a secure user-controlled source and must never be committed.
- IHttpTransport is injected. This keeps networking and TLS implementation separate from the conversation engine and allows deterministic tests with a fake transport.
- The adapter validates generation options, handles non-2xx API responses, decodes JSON string escapes, and does not include the API key in error messages.

## Limitations
This milestone provides the API adapter and its testable HTTP boundary, not a production network transport or a fully wired desktop setup. The application must supply a secure IHttpTransport implementation and load credentials securely before making live API calls. Persistent memory and retrieval are separate components; tool execution, multi-agent scheduling, speech, and rendered avatars are not included here.
