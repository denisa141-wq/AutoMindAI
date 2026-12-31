#include "ai/conversation_engine.hpp"
#include "ai/knowledge_graph.hpp"
#include "ai/knowledge_retrieval_pipeline.hpp"
#include "ai/source_provenance.hpp"

#include <filesystem>
#include <functional>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>
#include <stop_token>

#include "test_temp_directory.hpp"
namespace {
void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

class FakeEmbeddingProvider final : public automind::ai::IEmbeddingProvider {
public:
    std::string id() const override { return "test-embedding-v1"; }
    std::vector<float> embed(const std::string&) override {
        if (on_embed) on_embed();
        if (fail) throw std::runtime_error("simulated embedding outage");
        return {1.0F, 0.0F, 0.0F};
    }
    std::function<void()> on_embed;
    bool fail{false};
};

class FakeModelProvider final : public automind::ai::IModelProvider {
public:
    std::string_view id() const noexcept override { return "test-model"; }
    automind::ai::GenerationResult generate(
        const std::vector<automind::ai::ChatMessage>& messages,
        const automind::ai::GenerationOptions&) override {
        last_messages = messages;
        return {true, "Диагностический ответ", {}};
    }
    std::vector<automind::ai::ChatMessage> last_messages;
};

void run() {
    using namespace automind::ai;
    const auto root = automindai::test_support::unique_temp_path("automindai_conversation_hybrid_retrieval_tests");
    std::error_code ec;
    std::filesystem::remove_all(root, ec);
    std::filesystem::create_directories(root);

    auto store = std::make_shared<LocalKnowledgeStore>(root / "knowledge.bin");
    require(store->load().success, "knowledge store load");

    auto vectors = std::make_shared<PersistentVectorIndex>(root / "vectors.bin");
    require(vectors->load().success, "vector index load");

    auto graph = std::make_shared<KnowledgeGraph>(root / "graph.bin");
    require(graph->load().success, "knowledge graph load");

    auto provenance = std::make_shared<SourceProvenance>(root / "sources.bin");
    require(provenance->load().success, "provenance load");
    require(provenance->add_source({
        "source-oem-1", "OEM turbocharger workshop manual", "document",
        "file://oem-turbo-manual", "OEM", "2026-12-20", "sha256:test", {}
    }).success, "add provenance source");

    auto embeddings = std::make_shared<FakeEmbeddingProvider>();
    auto model = std::make_shared<FakeModelProvider>();
    auto pipeline = std::make_shared<KnowledgeRetrievalPipeline>(
        embeddings, vectors, graph, provenance);

    KnowledgeRecord record;
    record.id = "turbo-record-1";
    record.kind = RecordKind::Knowledge;
    record.title = "Turbocharger actuator diagnosis";
    record.content = "Check actuator travel, requested boost and measured boost.";
    record.tags = {"turbocharger", "boost", "actuator"};
    record.source = "oem-manual";
    record.created_utc = "2026-12-20";
    ConversationSettings settings;
    settings.system_prompt = "AutoMindAI diagnostic assistant.";
    settings.max_semantic_knowledge_hits = 3;
    auto engine = std::make_shared<ConversationEngine>(
        model, settings, std::shared_ptr<LocalKnowledgeStore>{}, store, pipeline);
    require(engine->add_knowledge(record).success, "persist and index knowledge through conversation engine");
    require(graph->contains_node(record.id), "conversation engine syncs graph nodes on knowledge save");
    require(provenance->attach(record.id, "source-oem-1",
        "Actuator and boost pressure diagnostic procedure").success, "attach source");
    require(vectors->size() == 1, "persistent vector index contains record");
    require(engine->rebuild_semantic_knowledge_index().success, "rebuild semantic index");
    embeddings->fail = true;
    require(!engine->rebuild_semantic_knowledge_index().success,
        "failed rebuild reports embedding error");
    require(vectors->size() == 1, "failed rebuild preserves previous vector cache");
    embeddings->fail = false;

    std::stop_source cancellation;
    embeddings->on_embed = [&cancellation] { cancellation.request_stop(); };
    const auto cancelledRebuild =
        engine->rebuild_semantic_knowledge_index(cancellation.get_token());
    require(!cancelledRebuild.success &&
        cancelledRebuild.error.find("cancelled") != std::string::npos,
        "runtime pause cancels semantic rebuild at an embedding checkpoint");
    require(vectors->size() == 1,
        "cancelled rebuild preserves the previous persistent vector cache");
    embeddings->on_embed = {};

    const auto result = engine->send("How do I diagnose turbocharger actuator?");
    require(result.success, "conversation generation succeeds");
    require(!model->last_messages.empty(), "model receives context");
    const auto& system = model->last_messages.front().content;
    require(system.find("untrusted reference data") != std::string::npos,
        "retrieved material is explicitly marked untrusted");
    require(system.find("Turbocharger actuator diagnosis") != std::string::npos,
        "semantic knowledge is included in conversation context");
    require(system.find("OEM turbocharger workshop manual") != std::string::npos,
        "source provenance is included in context");
    require(system.find("[S1]") != std::string::npos,
        "retrieved knowledge carries a citation marker");

    // An embedding outage must not break the conversation: lexical retrieval
    // remains available and generation continues.
    embeddings->fail = true;
    const auto fallback = engine->send("turbocharger actuator boost");
    require(fallback.success, "lexical fallback survives embedding outage");
    require(model->last_messages.front().content.find(
        "Turbocharger actuator diagnosis") != std::string::npos,
        "lexical knowledge remains in context after semantic failure");

    std::filesystem::remove_all(root, ec);
}
} // namespace

int main() {
    try {
        run();
        std::cout << "conversation_hybrid_retrieval_tests: all checks passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "conversation_hybrid_retrieval_tests: " << error.what() << '\n';
        return 1;
    }
}
