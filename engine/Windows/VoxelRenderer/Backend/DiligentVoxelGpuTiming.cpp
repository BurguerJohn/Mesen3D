#include "Common.h"
#include "DiligentVoxelRenderer.h"
#include "../Runtime/VoxelPathQualityStatus.h"
#include "Core/Shared/MessageManager.h"

#include <d3d11.h>
#include <psapi.h>
#include <algorithm>
#include <iterator>
#include <limits>
#include <string>

namespace VoxelRenderer
{
	bool DiligentVoxelRenderer::CreateEnhancedGpuTimingQueries()
	{
		ReleaseEnhancedGpuTimingQueries();
		if(_d3d11Device == nullptr) return false;
		D3D11_QUERY_DESC query = {};
		for(EnhancedGpuTimingSlot& slot : _enhancedGpuTiming) {
			query.Query = D3D11_QUERY_TIMESTAMP_DISJOINT;
			if(FAILED(_d3d11Device->CreateQuery(&query, &slot.Disjoint)) ||
				slot.Disjoint == nullptr) {
				ReleaseEnhancedGpuTimingQueries();
				return false;
			}
			query.Query = D3D11_QUERY_TIMESTAMP;
			for(ID3D11Query*& timestamp : slot.Timestamps) {
				if(FAILED(_d3d11Device->CreateQuery(&query, &timestamp)) ||
					timestamp == nullptr) {
					ReleaseEnhancedGpuTimingQueries();
					return false;
				}
			}
		}
		GetPathQualityStatusStorage().QueriesHealthy.store(
			1, std::memory_order_release
		);
		return true;
	}

	void DiligentVoxelRenderer::ReleaseEnhancedGpuTimingQueries()
	{
		_activeEnhancedGpuTiming = nullptr;
		for(EnhancedGpuTimingSlot& slot : _enhancedGpuTiming) {
			if(slot.Disjoint != nullptr) slot.Disjoint->Release();
			for(ID3D11Query*& timestamp : slot.Timestamps) {
				if(timestamp != nullptr) timestamp->Release();
				timestamp = nullptr;
			}
			slot = {};
		}
		_enhancedGpuTimeUs.Reset();
		for(GpuTelemetryWindow<512>& stage : _enhancedStageGpuTimeUs) {
			stage.Reset();
		}
	}

	void DiligentVoxelRenderer::RecordEnhancedGpuTelemetrySample(
		uint32_t totalMicroseconds,
		const std::array<uint32_t, EnhancedGpuStageCount>& stageMicroseconds
	)
	{
		if(!_enhancedGpuTelemetryEnabled) return;
		_enhancedGpuTimeUs.Add(totalMicroseconds);
		for(size_t index = 0; index < _enhancedStageGpuTimeUs.size(); index++) {
			_enhancedStageGpuTimeUs[index].Add(stageMicroseconds[index]);
		}
		const uint64_t sampleCount = _enhancedGpuTimeUs.GetTotalSamples();
		if(sampleCount == 0 || sampleCount % 600 != 0) return;

		PROCESS_MEMORY_COUNTERS_EX memory = {};
		const bool memoryAvailable = GetProcessMemoryInfo(
			GetCurrentProcess(),
			reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&memory),
			(DWORD)sizeof(memory)
		) != FALSE;
		const uint64_t privateBytes = memoryAvailable
			? (uint64_t)memory.PrivateUsage : 0;
		MessageManager::LogDiagnostic(
			"VoxelRenderer Enhanced telemetry: samples=" +
			std::to_string(sampleCount) +
			", window=" + std::to_string(_enhancedGpuTimeUs.GetCount()) +
			", gpuUs=p50/" + std::to_string(_enhancedGpuTimeUs.Percentile(50)) +
			" p95/" + std::to_string(_enhancedGpuTimeUs.Percentile(95)) +
			" p99/" + std::to_string(_enhancedGpuTimeUs.Percentile(99)) +
			" max/" + std::to_string(_enhancedGpuTimeUs.Maximum()) +
			", stageP95Us=expansion/" +
			std::to_string(_enhancedStageGpuTimeUs[0].Percentile(95)) +
			" raster/" +
			std::to_string(_enhancedStageGpuTimeUs[1].Percentile(95)) +
			" gtao/" +
			std::to_string(_enhancedStageGpuTimeUs[2].Percentile(95)) +
			" denoise/" +
			std::to_string(_enhancedStageGpuTimeUs[3].Percentile(95)) +
			" bloomPresent/" +
			std::to_string(_enhancedStageGpuTimeUs[4].Percentile(95)) +
			", queryFailures=" + std::to_string(_enhancedTimingQueryFailures) +
			", fallbacks=" + std::to_string(
				_optimizationStats.EnhancedFallbacks
			) +
			", gtaoIntensity=" + std::to_string(
				_pathEffectiveQuality.Visual.GtaoIntensity
			) +
			", bloomLevels=" + std::to_string(
				_pathEffectiveQuality.BloomLevels
			) +
			", boundedBytes=" + std::to_string(_pathBoundedBytes) +
			", privateBytes=" + std::to_string(privateBytes) + "."
		);
	}

	DiligentVoxelRenderer::EnhancedGpuTimingSlot*
	DiligentVoxelRenderer::BeginEnhancedGpuTiming(uint64_t frameNumber)
	{
		_activeEnhancedGpuTiming = nullptr;
		if(_d3d11Context == nullptr || _enhancedGpuTiming.empty()) return nullptr;
		EnhancedGpuTimingSlot& slot =
			_enhancedGpuTiming[frameNumber % _enhancedGpuTiming.size()];
		if(slot.Disjoint == nullptr || slot.Timestamps[0] == nullptr) {
			return nullptr;
		}
		if(slot.Pending) {
			D3D11_QUERY_DATA_TIMESTAMP_DISJOINT disjoint = {};
			UINT64 timestamps[EnhancedGpuStageCount + 1] = {};
			const UINT flags = D3D11_ASYNC_GETDATA_DONOTFLUSH;
			HRESULT result = _d3d11Context->GetData(
				slot.Disjoint, &disjoint, sizeof(disjoint), flags
			);
			if(result == S_FALSE) return nullptr;
			for(uint32_t index = 0;
				result == S_OK && index <= EnhancedGpuStageCount; index++) {
				result = _d3d11Context->GetData(
					slot.Timestamps[index], &timestamps[index],
					sizeof(timestamps[index]), flags
				);
				if(result == S_FALSE) return nullptr;
			}
			if(FAILED(result)) {
				_enhancedTimingQueryFailures++;
				PathQualityStatusStorage& status =
					GetPathQualityStatusStorage();
				status.QueriesHealthy.store(0, std::memory_order_release);
				status.QueryFailureCount.store(
					_enhancedTimingQueryFailures, std::memory_order_relaxed
				);
			} else if(slot.Valid && !disjoint.Disjoint &&
				disjoint.Frequency != 0 &&
				timestamps[EnhancedGpuStageCount] >= timestamps[0]) {
				auto microseconds = [&](uint32_t begin, uint32_t end) {
					if(timestamps[end] < timestamps[begin]) return uint32_t(0);
					const double value = (double)(timestamps[end] -
						timestamps[begin]) * 1000000.0 /
						(double)disjoint.Frequency;
					return (uint32_t)(std::min)(
						value, (double)UINT32_MAX
					);
				};
				auto milliseconds = [&](uint32_t begin, uint32_t end) {
					return (float)((double)(timestamps[end] -
						timestamps[begin]) * 1000.0 /
						(double)disjoint.Frequency);
				};
				const float total = milliseconds(0, EnhancedGpuStageCount);
				PathQualityStatusStorage& status =
					GetPathQualityStatusStorage();
				status.TotalGpuMilliseconds.store(total,
					std::memory_order_relaxed);
				status.ExpansionGpuMilliseconds.store(milliseconds(0, 1),
					std::memory_order_relaxed);
				status.RasterGpuMilliseconds.store(milliseconds(1, 2),
					std::memory_order_relaxed);
				// V1 names are frozen ABI. Grid remains retired, while the former
				// ray-trace slot now reports the active GTAO compute stage.
				status.GridGpuMilliseconds.store(0.0f,
					std::memory_order_relaxed);
				status.RayTraceGpuMilliseconds.store(milliseconds(2, 3),
					std::memory_order_relaxed);
				status.DenoiseGpuMilliseconds.store(milliseconds(3, 4),
					std::memory_order_relaxed);
				status.BloomPresentGpuMilliseconds.store(milliseconds(4, 5),
					std::memory_order_relaxed);
				status.QueriesHealthy.store(1, std::memory_order_release);
				status.EffectiveTier.store(
					(uint32_t)PathQualityTier::High,
					std::memory_order_release
				);
				status.TransitionCount.store(0, std::memory_order_relaxed);
				// Publish the freshness token only after the complete sample and its
				// stage timings are visible to status readers.
				status.LastSampleFrame.store(
					slot.FrameNumber, std::memory_order_release
				);
				std::array<uint32_t, EnhancedGpuStageCount> stageUs = {};
				for(uint32_t index = 0; index < EnhancedGpuStageCount; index++) {
					stageUs[index] = microseconds(index, index + 1);
				}
				RecordEnhancedGpuTelemetrySample(
					microseconds(0, EnhancedGpuStageCount), stageUs
				);
			}
			slot.Pending = false;
		}
		_d3d11Context->Begin(slot.Disjoint);
		_d3d11Context->End(slot.Timestamps[0]);
		slot.FrameNumber = frameNumber;
		slot.WrittenStages = 0;
		slot.Pending = true;
		slot.Valid = false;
		_activeEnhancedGpuTiming = &slot;
		return &slot;
	}

	void DiligentVoxelRenderer::MarkEnhancedGpuStage(EnhancedGpuStage stage)
	{
		if(_activeEnhancedGpuTiming == nullptr || _d3d11Context == nullptr) return;
		const uint32_t target = (uint32_t)stage + 1;
		while(_activeEnhancedGpuTiming->WrittenStages < target) {
			const uint32_t endpoint =
				_activeEnhancedGpuTiming->WrittenStages + 1;
			_d3d11Context->End(
				_activeEnhancedGpuTiming->Timestamps[endpoint]
			);
			_activeEnhancedGpuTiming->WrittenStages++;
		}
	}

	void DiligentVoxelRenderer::EndEnhancedGpuTiming(bool valid)
	{
		if(_activeEnhancedGpuTiming == nullptr || _d3d11Context == nullptr) return;
		while(_activeEnhancedGpuTiming->WrittenStages < EnhancedGpuStageCount) {
			const uint32_t endpoint =
				_activeEnhancedGpuTiming->WrittenStages + 1;
			_d3d11Context->End(
				_activeEnhancedGpuTiming->Timestamps[endpoint]
			);
			_activeEnhancedGpuTiming->WrittenStages++;
		}
		_activeEnhancedGpuTiming->Valid = valid;
		_d3d11Context->End(_activeEnhancedGpuTiming->Disjoint);
		_activeEnhancedGpuTiming = nullptr;
	}

	bool DiligentVoxelRenderer::CreateCompactQueries()
	{
		ReleaseCompactQueries();
		if(_d3d11Device == nullptr) return false;

		D3D11_QUERY_DESC query = {};
		query.Query = D3D11_QUERY_EVENT;
		for(ID3D11Query*& fence : _compactObjectFences) {
			if(FAILED(_d3d11Device->CreateQuery(&query, &fence)) ||
				fence == nullptr) {
				ReleaseCompactQueries();
				return false;
			}
		}

		for(CompactGpuTimingSlot& slot : _compactGpuTiming) {
			query.Query = D3D11_QUERY_TIMESTAMP_DISJOINT;
			if(FAILED(_d3d11Device->CreateQuery(&query, &slot.Disjoint)) ||
				slot.Disjoint == nullptr) {
				ReleaseCompactQueries();
				return false;
			}
			query.Query = D3D11_QUERY_TIMESTAMP;
			if(FAILED(_d3d11Device->CreateQuery(&query, &slot.Start)) ||
				slot.Start == nullptr ||
				FAILED(_d3d11Device->CreateQuery(&query, &slot.End)) ||
				slot.End == nullptr) {
				ReleaseCompactQueries();
				return false;
			}
		}
		if(_gpuTelemetryEnabled) {
			bool statisticsReady = true;
			query.Query = D3D11_QUERY_PIPELINE_STATISTICS;
			for(CompactGpuTimingSlot& slot : _compactGpuTiming) {
				if(FAILED(_d3d11Device->CreateQuery(
					&query,
					&slot.RasterStatistics
				)) || slot.RasterStatistics == nullptr) {
					statisticsReady = false;
					break;
				}
			}
			if(!statisticsReady) {
				for(CompactGpuTimingSlot& slot : _compactGpuTiming) {
					if(slot.RasterStatistics != nullptr) {
						slot.RasterStatistics->Release();
						slot.RasterStatistics = nullptr;
					}
				}
				MessageManager::LogDiagnostic(
					"VoxelRenderer compact pipeline statistics unavailable; "
					"timestamp telemetry and rendering remain active."
				);
			}
		}
		return true;
	}

	void DiligentVoxelRenderer::ReleaseCompactQueries()
	{
		for(size_t index = 0; index < std::size(_compactObjectFences);
			index++) {
			if(_compactObjectFences[index] != nullptr) {
				_compactObjectFences[index]->Release();
				_compactObjectFences[index] = nullptr;
			}
			_compactObjectFencePending[index] = false;
		}
		for(CompactGpuTimingSlot& slot : _compactGpuTiming) {
			if(slot.Disjoint != nullptr) slot.Disjoint->Release();
			if(slot.Start != nullptr) slot.Start->Release();
			if(slot.End != nullptr) slot.End->Release();
			if(slot.RasterStatistics != nullptr) {
				slot.RasterStatistics->Release();
			}
			slot = {};
		}
		_compactGpuTimeUs.fill(0);
		_compactGpuTimeSampleCount = 0;
		_compactGpuTimeSampleIndex = 0;
		_compactBusyObjectSlotFrames = 0;
		_compactQueryFailures = 0;
		_compactVsInvocations.Reset();
		_compactPsInvocations.Reset();
		_compactIaPrimitives.Reset();
		_compactClipperPrimitives.Reset();
	}

	DiligentVoxelRenderer::CompactSlotAvailability
	DiligentVoxelRenderer::PollCompactObjectSlot(uint32_t slotIndex)
	{
		if(slotIndex >= std::size(_compactObjectFences) ||
			_d3d11Context == nullptr ||
			_compactObjectFences[slotIndex] == nullptr) {
			_compactQueryFailures++;
			return CompactSlotAvailability::QueryFailure;
		}
		if(!_compactObjectFencePending[slotIndex]) {
			return CompactSlotAvailability::Available;
		}
		const HRESULT result = _d3d11Context->GetData(
			_compactObjectFences[slotIndex],
			nullptr,
			0,
			D3D11_ASYNC_GETDATA_DONOTFLUSH
		);
		if(result == S_OK) {
			_compactObjectFencePending[slotIndex] = false;
			return CompactSlotAvailability::Available;
		}
		if(result == S_FALSE) {
			return CompactSlotAvailability::Busy;
		}
		_compactQueryFailures++;
		return CompactSlotAvailability::QueryFailure;
	}

	void DiligentVoxelRenderer::FinishCompactObjectSlot(uint32_t slotIndex)
	{
		if(slotIndex >= std::size(_compactObjectFences) ||
			_d3d11Context == nullptr ||
			_compactObjectFences[slotIndex] == nullptr) {
			_compactQueryFailures++;
			return;
		}
		_d3d11Context->End(_compactObjectFences[slotIndex]);
		_compactObjectFencePending[slotIndex] = true;
	}

	DiligentVoxelRenderer::CompactGpuTimingSlot*
	DiligentVoxelRenderer::BeginCompactGpuTiming(uint64_t frameNumber)
	{
		if(_d3d11Context == nullptr || _compactGpuTiming.empty()) return nullptr;
		CompactGpuTimingSlot& slot =
			_compactGpuTiming[frameNumber % _compactGpuTiming.size()];
		if(slot.Disjoint == nullptr || slot.Start == nullptr ||
			slot.End == nullptr) {
			_compactQueryFailures++;
			return nullptr;
		}
		if(slot.Pending) {
			D3D11_QUERY_DATA_TIMESTAMP_DISJOINT disjoint = {};
			UINT64 start = 0;
			UINT64 end = 0;
			const UINT flags = D3D11_ASYNC_GETDATA_DONOTFLUSH;
			const HRESULT disjointResult = _d3d11Context->GetData(
				slot.Disjoint, &disjoint, sizeof(disjoint), flags
			);
			if(disjointResult == S_FALSE) return nullptr;
			const HRESULT startResult = disjointResult == S_OK
				? _d3d11Context->GetData(
					slot.Start, &start, sizeof(start), flags
				) : disjointResult;
			const HRESULT endResult = startResult == S_OK
				? _d3d11Context->GetData(
					slot.End, &end, sizeof(end), flags
				) : startResult;
			D3D11_QUERY_DATA_PIPELINE_STATISTICS statistics = {};
			const HRESULT statisticsResult = endResult == S_OK &&
				slot.RasterStatistics != nullptr
				? _d3d11Context->GetData(
					slot.RasterStatistics,
					&statistics,
					sizeof(statistics),
					flags
				) : endResult;
			if(startResult == S_FALSE || endResult == S_FALSE ||
				statisticsResult == S_FALSE) return nullptr;
			if(disjointResult == S_OK && startResult == S_OK &&
				endResult == S_OK && !disjoint.Disjoint &&
				disjoint.Frequency != 0 && end >= start) {
				const double microseconds =
					(double)(end - start) * 1000000.0 /
					(double)disjoint.Frequency;
				_compactGpuTimeUs[_compactGpuTimeSampleIndex] =
					(uint32_t)std::min<double>(microseconds, UINT32_MAX);
				_compactGpuTimeSampleIndex =
					(_compactGpuTimeSampleIndex + 1) %
					_compactGpuTimeUs.size();
				_compactGpuTimeSampleCount = std::min(
					_compactGpuTimeSampleCount + 1,
					_compactGpuTimeUs.size()
				);
				if(slot.RasterStatistics != nullptr &&
					statisticsResult == S_OK) {
					auto bounded = [](UINT64 value) {
						return (uint32_t)(std::min)(
							value,
							(UINT64)UINT32_MAX
						);
					};
					_compactVsInvocations.Add(bounded(
						statistics.VSInvocations
					));
					_compactPsInvocations.Add(bounded(
						statistics.PSInvocations
					));
					_compactIaPrimitives.Add(bounded(
						statistics.IAPrimitives
					));
					_compactClipperPrimitives.Add(bounded(
						statistics.CPrimitives
					));
				}
			} else if(FAILED(disjointResult) || FAILED(startResult) ||
				FAILED(endResult) || FAILED(statisticsResult)) {
				_compactQueryFailures++;
			}
			slot.Pending = false;
		}
		_d3d11Context->Begin(slot.Disjoint);
		_d3d11Context->End(slot.Start);
		slot.Pending = true;
		slot.RasterStatisticsActive = false;
		return &slot;
	}

	void DiligentVoxelRenderer::EndCompactGpuTiming(
		CompactGpuTimingSlot* slot
	)
	{
		if(slot == nullptr || _d3d11Context == nullptr) return;
		_d3d11Context->End(slot->End);
		_d3d11Context->End(slot->Disjoint);
	}

	bool DiligentVoxelRenderer::CreateLegacyGpuTimingQueries()
	{
		ReleaseLegacyGpuTimingQueries();
		if(_d3d11Device == nullptr) return false;
		D3D11_QUERY_DESC query = {};
		for(CompactGpuTimingSlot& slot : _legacyGpuTiming) {
			query.Query = D3D11_QUERY_TIMESTAMP_DISJOINT;
			if(FAILED(_d3d11Device->CreateQuery(&query, &slot.Disjoint)) ||
				slot.Disjoint == nullptr) {
				ReleaseLegacyGpuTimingQueries();
				return false;
			}
			query.Query = D3D11_QUERY_TIMESTAMP;
			if(FAILED(_d3d11Device->CreateQuery(&query, &slot.Start)) ||
				slot.Start == nullptr ||
				FAILED(_d3d11Device->CreateQuery(&query, &slot.End)) ||
				slot.End == nullptr) {
				ReleaseLegacyGpuTimingQueries();
				return false;
			}
		}
		return true;
	}

	void DiligentVoxelRenderer::ReleaseLegacyGpuTimingQueries()
	{
		for(CompactGpuTimingSlot& slot : _legacyGpuTiming) {
			if(slot.Disjoint != nullptr) slot.Disjoint->Release();
			if(slot.Start != nullptr) slot.Start->Release();
			if(slot.End != nullptr) slot.End->Release();
			slot = {};
		}
		_legacyGpuTimeUs.fill(0);
		_legacyGpuTimeSampleCount = 0;
		_legacyGpuTimeSampleIndex = 0;
		_legacyGpuQueryFailures = 0;
	}

	DiligentVoxelRenderer::CompactGpuTimingSlot*
	DiligentVoxelRenderer::BeginLegacyGpuTiming(uint64_t frameNumber)
	{
		if(!_gpuTelemetryEnabled || _d3d11Context == nullptr ||
			_legacyGpuTiming.empty()) {
			return nullptr;
		}
		CompactGpuTimingSlot& slot =
			_legacyGpuTiming[frameNumber % _legacyGpuTiming.size()];
		if(slot.Disjoint == nullptr || slot.Start == nullptr ||
			slot.End == nullptr) {
			_legacyGpuQueryFailures++;
			return nullptr;
		}
		if(slot.Pending) {
			D3D11_QUERY_DATA_TIMESTAMP_DISJOINT disjoint = {};
			UINT64 start = 0;
			UINT64 end = 0;
			const UINT flags = D3D11_ASYNC_GETDATA_DONOTFLUSH;
			const HRESULT disjointResult = _d3d11Context->GetData(
				slot.Disjoint, &disjoint, sizeof(disjoint), flags
			);
			if(disjointResult == S_FALSE) return nullptr;
			const HRESULT startResult = disjointResult == S_OK
				? _d3d11Context->GetData(
					slot.Start, &start, sizeof(start), flags
				) : disjointResult;
			const HRESULT endResult = startResult == S_OK
				? _d3d11Context->GetData(
					slot.End, &end, sizeof(end), flags
				) : startResult;
			if(startResult == S_FALSE || endResult == S_FALSE) return nullptr;
			if(disjointResult == S_OK && startResult == S_OK &&
				endResult == S_OK && !disjoint.Disjoint &&
				disjoint.Frequency != 0 && end >= start) {
				const double microseconds =
					(double)(end - start) * 1000000.0 /
					(double)disjoint.Frequency;
				_legacyGpuTimeUs[_legacyGpuTimeSampleIndex] =
					(uint32_t)std::min<double>(microseconds, UINT32_MAX);
				_legacyGpuTimeSampleIndex =
					(_legacyGpuTimeSampleIndex + 1) %
					_legacyGpuTimeUs.size();
				_legacyGpuTimeSampleCount = std::min(
					_legacyGpuTimeSampleCount + 1,
					_legacyGpuTimeUs.size()
				);
			} else if(FAILED(disjointResult) || FAILED(startResult) ||
				FAILED(endResult)) {
				_legacyGpuQueryFailures++;
			}
			slot.Pending = false;
		}
		_d3d11Context->Begin(slot.Disjoint);
		_d3d11Context->End(slot.Start);
		slot.Pending = true;
		return &slot;
	}

	void DiligentVoxelRenderer::EndLegacyGpuTiming(
		CompactGpuTimingSlot* slot
	)
	{
		if(slot == nullptr || _d3d11Context == nullptr) return;
		_d3d11Context->End(slot->End);
		_d3d11Context->End(slot->Disjoint);
	}

}
