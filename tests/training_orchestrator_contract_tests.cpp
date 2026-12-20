#include "learning/training_orchestrator.hpp"

#include <cassert>
#include <cmath>

using namespace automind::learning;

int main() {
    assert(TrainingOrchestrator::isAllowedGatewayUrl(QStringLiteral("http://127.0.0.1:8765")));
    assert(TrainingOrchestrator::isAllowedGatewayUrl(QStringLiteral("http://[::1]:8765")));
    assert(TrainingOrchestrator::isAllowedGatewayUrl(QStringLiteral("http://localhost:8765")));
    assert(!TrainingOrchestrator::isAllowedGatewayUrl(QStringLiteral("https://example.com")));
    assert(!TrainingOrchestrator::isAllowedGatewayUrl(QStringLiteral("http://example.com")));
    assert(!TrainingOrchestrator::isAllowedGatewayUrl(QStringLiteral("http://127.0.0.1:8765/path")));
    assert(!TrainingOrchestrator::isAllowedGatewayUrl(QStringLiteral("http://user:pass@127.0.0.1:8765")));
    assert(TrainingOrchestrator::isValidCandidateVersion(QStringLiteral("v20261220_123456_abcdef12")));
    assert(!TrainingOrchestrator::isValidCandidateVersion(QStringLiteral("../active")));
    assert(!TrainingOrchestrator::isValidCandidateVersion(QStringLiteral("v20261220_123456_ABCDEF12")));

    TrainingRequest request;
    request.datasetPath = QStringLiteral("/tmp/datasets/train.jsonl");
    QString error;
    assert(TrainingOrchestrator::validateRequest(request, &error));
    request.mode = QStringLiteral("unknown");
    assert(!TrainingOrchestrator::validateRequest(request, &error));
    request.mode = QStringLiteral("sft");
    request.datasetPath = QStringLiteral("../train.jsonl");
    assert(!TrainingOrchestrator::validateRequest(request, &error));
    request.datasetPath = QStringLiteral("/tmp/train.jsonl");
    request.learningRate = std::nan("");
    assert(!TrainingOrchestrator::validateRequest(request, &error));
    request.learningRate = 2.0e-4;
    request.epochs = 11;
    assert(!TrainingOrchestrator::validateRequest(request, &error));
    request.epochs = 1;
    request.baseModel = QStringLiteral("../untrusted/model");
    assert(!TrainingOrchestrator::validateRequest(request, &error));
    return 0;
}
