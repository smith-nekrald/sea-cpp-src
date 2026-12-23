// Implementation for public IpoptBackend methods.

// Author: Aliaksandr Nekrashevich
// Email: aliaksandr.nekrashevich@queensu.ca
// (c) Smith School of Business, 2023
// (c) Smith School of Business, 2025

#include "deterministic_backend.h"
#include "../lagrangian_relaxation/index.h"

#include <string>
#include <memory>

namespace sea {
namespace backend {

using EventType = InputData::Event::Type;
using ArcType = InputData::Arc::Type;
using std::size_t;

DeterministicBackend::DeterministicBackend(
        const DeterministicBackendConfig& aConfig) : config (aConfig) {
    std::string filePath = "deterministic_index_map_" + makeUniqueFileName();
    ManagerConfig indexMapConfig = {config.needMemory, filePath, true};
    indexManager = std::make_shared<DataManager<IpoptIndexMap>>(indexMapConfig);
    createIndexMap(config.inputManager->getConstData(),
            indexManager->get(), config.needDescriptionsInIndex);
    logIndexMapStats();
    canInitVariables = false;
    lastVariables.clear();
    ignoreSpot = false;
    utilizationRatio = config.defaultUtilizationRatio;
}

void DeterministicBackend::moveDecisionToTime(
        TimeParameters timeParameters,
        DecisionManagerPtr decisionManager,
        ConstActionManagerPtr actionManager,
        double* objectiveEstimation,
        DualVariables* duals) {
    recalculate(
        timeParameters, decisionManager, actionManager,
        true, nullptr, objectiveEstimation, duals);
}

vector<bool> DeterministicBackend::provideAllotments(double* objectiveEstimation) {
    std::string filePath = "decision_" + makeUniqueFileName();
    ManagerConfig decisionConfig = {config.needMemory, filePath, true};
    TimeParameters timeParameters;
    timeParameters.allotmentsSupplied = false;
    timeParameters.timeEvent = 0;
    vector<bool> answer;
    recalculate(timeParameters, nullptr, nullptr, false, &answer, objectiveEstimation);
    logSelectedAllotments(answer, BackendType::IPOPT);
    return answer;
}

DecisionManagerPtr DeterministicBackend::bendersQuery(
        const vector<bool>& selectedAllotments,
        double* objectiveEstimation, DualVariables* duals) {
    std::string filePath = "decision_" + makeUniqueFileName();
    ManagerConfig decisionConfig = {config.needMemory, filePath, true};

    DecisionManagerPtr decisionManager = std::make_shared<DataManager<Decision>>(decisionConfig);
    createDecision(config.inputManager->getConstData(), decisionManager->get());
    assert(config.inputManager->getConstData().allotments.size() == selectedAllotments.size());
    decisionManager->get()->allotmentAccepted = selectedAllotments;

    TimeParameters timeParameters;
    timeParameters.allotmentsSupplied = true;
    timeParameters.timeEvent = 0;

    assert(config.inputManager->getConstData().allotments.size() == selectedAllotments.size());
    decisionManager->get()->allotmentAccepted = selectedAllotments;

    recalculate(
        timeParameters, decisionManager, nullptr, true, nullptr, objectiveEstimation, duals);
    return decisionManager;
}


} // namespace backend
} // namespace sea

