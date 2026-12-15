#include "Common.h"
#include "DiligentVoxelRenderer.h"
#include "DiligentVoxelBufferPolicy.h"
#include "DiligentVoxelGpuTypes.h"
#include "../Compact/GpuTilePacketValidator.h"
#include "../Compact/GpuTileReferenceExpander.h"
#include "../Profile/VoxelProfileSettings.h"
#include "../Runtime/VoxelGeometryTelemetry.h"
#include "Core/Shared/MessageManager.h"
#include "External/DiligentCore/Graphics/GraphicsEngine/interface/Buffer.h"
#include "External/DiligentCore/Graphics/GraphicsEngine/interface/DeviceContext.h"
#include "External/DiligentCore/Graphics/GraphicsEngine/interface/PipelineState.h"
#include "External/DiligentCore/Graphics/GraphicsEngine/interface/RenderDevice.h"
#include "External/DiligentCore/Graphics/GraphicsEngine/interface/ShaderResourceBinding.h"
#include "External/DiligentCore/Graphics/GraphicsEngine/interface/Texture.h"
#include "External/DiligentCore/Graphics/GraphicsTools/interface/MapHelper.hpp"

#include <d3d11.h>
#include <dxgi1_4.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstring>
#include <iterator>
#include <limits>
#include <numeric>
#include <string>
#include <vector>

using VoxelRenderer::BackendDetails::ComputeCompactStructuredBufferCapacity;
using VoxelRenderer::BackendDetails::BuildFaceScanLayout;
using VoxelRenderer::BackendDetails::FaceScanOutputBufferIndex;
using VoxelRenderer::BackendDetails::FaceStreamConstants;
using VoxelRenderer::BackendDetails::FaceStreamDispatchThreads;
using VoxelRenderer::BackendDetails::FaceStreamFacesPerBlock;
using VoxelRenderer::BackendDetails::FaceStreamMaximumBlockCount;
using VoxelRenderer::BackendDetails::FrameConstants;
using VoxelRenderer::BackendDetails::MaxVoxelInstances;

namespace VoxelRenderer
{
	bool DiligentVoxelRenderer::EnsureBackgroundFaceStreamCapacity(
		uint32_t blockCount
	)
	{
		if(!_faceStreamSupported || blockCount == 0 ||
			blockCount > FaceStreamMaximumBlockCount) {
			return false;
		}
		const BackendDetails::FaceScanLayout layout =
			BuildFaceScanLayout(blockCount);
		if(!layout.IsValid()) return false;
		const uint64_t requiredRecordBytes = (uint64_t)blockCount *
			FaceStreamFacesPerBlock * sizeof(uint32_t);
		const uint64_t requiredScratchBytes =
			(uint64_t)layout.ScratchElementCount * sizeof(uint32_t);
		const uint64_t recordCapacity =
			ComputeCompactStructuredBufferCapacity(
				requiredRecordBytes,
				sizeof(uint32_t)
			);
		const uint64_t scratchCapacity =
			ComputeCompactStructuredBufferCapacity(
				requiredScratchBytes,
				sizeof(uint32_t)
			);
		if(recordCapacity == 0 || scratchCapacity == 0 ||
			recordCapacity / sizeof(uint32_t) > UINT32_MAX ||
			scratchCapacity / sizeof(uint32_t) > UINT32_MAX) {
			return false;
		}

		const bool replaceRecords =
			_compactBackground.FaceRecords == nullptr ||
			_compactBackground.FaceRecordCapacityBytes < requiredRecordBytes;
		const bool replaceScratch = _faceScratch[0] == nullptr ||
			_faceScratch[1] == nullptr ||
			_faceScratchCapacityBytes < requiredScratchBytes;
		const bool replaceArgs =
			_compactBackground.FaceIndirectArgs == nullptr;
		if(!replaceRecords && !replaceScratch && !replaceArgs) return true;

		Diligent::IBuffer* createdRecords = nullptr;
		Diligent::IBuffer* createdScratch[2] = {};
		Diligent::IBuffer* createdArgs = nullptr;
		auto releaseCreated = [&]() {
			if(createdRecords != nullptr) createdRecords->Release();
			for(Diligent::IBuffer*& scratch : createdScratch) {
				if(scratch != nullptr) scratch->Release();
			}
			if(createdArgs != nullptr) createdArgs->Release();
		};
		auto createStructured = [this](const char* name, uint64_t bytes,
			Diligent::IBuffer** output) {
			Diligent::BufferDesc desc;
			desc.Name = name;
			desc.Size = bytes;
			desc.Usage = Diligent::USAGE_DEFAULT;
			desc.BindFlags = Diligent::BIND_SHADER_RESOURCE |
				Diligent::BIND_UNORDERED_ACCESS;
			desc.Mode = Diligent::BUFFER_MODE_STRUCTURED;
			desc.ElementByteStride = sizeof(uint32_t);
			_device->CreateBuffer(desc, nullptr, output);
			return *output != nullptr;
		};
		if(replaceRecords && !createStructured(
			"SNES compact BG visible-face records",
			recordCapacity,
			&createdRecords
		)) {
			releaseCreated();
			return false;
		}
		if(replaceScratch && (!createStructured(
			"SNES visible-face scan scratch A",
			scratchCapacity,
			&createdScratch[0]
		) || !createStructured(
			"SNES visible-face scan scratch B",
			scratchCapacity,
			&createdScratch[1]
		))) {
			releaseCreated();
			return false;
		}
		if(replaceArgs) {
			Diligent::BufferDesc desc;
			desc.Name = "SNES compact BG visible-face indirect args";
			desc.Size = sizeof(BackendDetails::FaceStreamIndirectArgs);
			desc.Usage = Diligent::USAGE_DEFAULT;
			desc.BindFlags = Diligent::BIND_UNORDERED_ACCESS |
				Diligent::BIND_INDIRECT_DRAW_ARGS;
			desc.Mode = Diligent::BUFFER_MODE_RAW;
			_device->CreateBuffer(desc, nullptr, &createdArgs);
			if(createdArgs == nullptr) {
				releaseCreated();
				return false;
			}
		}

		if(createdRecords != nullptr) {
			if(_compactBackground.FaceRecords != nullptr) {
				_compactBackground.FaceRecords->Release();
			}
			_compactBackground.FaceRecords = createdRecords;
			createdRecords = nullptr;
			_compactBackground.FaceRecordCapacityBytes = recordCapacity;
			_compactBackground.FaceCapacity =
				(uint32_t)(recordCapacity / sizeof(uint32_t));
		}
		if(createdScratch[0] != nullptr) {
			for(uint32_t index = 0; index < 2; index++) {
				if(_faceScratch[index] != nullptr) {
					_faceScratch[index]->Release();
				}
				_faceScratch[index] = createdScratch[index];
				createdScratch[index] = nullptr;
			}
			_faceScratchCapacityBytes = scratchCapacity;
		}
		if(createdArgs != nullptr) {
			if(_compactBackground.FaceIndirectArgs != nullptr) {
				_compactBackground.FaceIndirectArgs->Release();
			}
			_compactBackground.FaceIndirectArgs = createdArgs;
			createdArgs = nullptr;
		}
		_compactBackground.FaceReady = false;
		return true;
	}

	bool DiligentVoxelRenderer::BindFaceStreamBuildResources(
		Diligent::IShaderResourceBinding* resources,
		Diligent::IBuffer* blocks,
		Diligent::IBuffer* input,
		Diligent::IBuffer* output,
		Diligent::IBuffer* records,
		Diligent::IBuffer* indirectArgs
	)
	{
		if(resources == nullptr) return false;
		auto bind = [&](const char* name, Diligent::IBuffer* buffer,
			Diligent::BUFFER_VIEW_TYPE viewType) {
			Diligent::IShaderResourceVariable* variable =
				resources->GetVariableByName(
					Diligent::SHADER_TYPE_COMPUTE,
					name
				);
			// Each compute entry point exposes only the resources it actually
			// consumes. Null buffers are intentionally skipped, but a non-null
			// buffer requires the exact reflected variable and view. Treating a
			// missing required variable as optional would let a shader-layout
			// regression publish stale records as a valid face stream.
			if(buffer == nullptr) return true;
			if(variable == nullptr) return false;
			Diligent::IBufferView* view = buffer->GetDefaultView(viewType);
			if(view == nullptr) return false;
			variable->Set(
				view,
				Diligent::SET_SHADER_RESOURCE_FLAG_ALLOW_OVERWRITE
			);
			return true;
		};
		return bind("g_FaceBlocksBuild", blocks,
			Diligent::BUFFER_VIEW_SHADER_RESOURCE) &&
			bind("g_FaceScratchInput", input,
				Diligent::BUFFER_VIEW_SHADER_RESOURCE) &&
			bind("g_FaceScratchOutputUav", output,
				Diligent::BUFFER_VIEW_UNORDERED_ACCESS) &&
			bind("g_FaceRecordsUav", records,
				Diligent::BUFFER_VIEW_UNORDERED_ACCESS) &&
			bind("g_FaceIndirectArgsUav", indirectArgs,
				Diligent::BUFFER_VIEW_UNORDERED_ACCESS);
	}

	bool DiligentVoxelRenderer::BuildBackgroundFaceStream(uint32_t blockCount)
	{
		if(!EnsureBackgroundFaceStreamCapacity(blockCount) ||
			_faceStreamConstants == nullptr ||
			_faceCountPipeline == nullptr || _faceScanPipeline == nullptr ||
			_faceScanAddPipeline == nullptr ||
			_faceScatterPipeline == nullptr || _faceArgsPipeline == nullptr) {
			return false;
		}
		const BackendDetails::FaceScanLayout layout =
			BuildFaceScanLayout(blockCount);
		if(!layout.IsValid()) return false;
		auto dispatch = [&](Diligent::IPipelineState* pipeline,
			Diligent::IShaderResourceBinding* resources,
			const FaceStreamConstants& values,
			Diligent::IBuffer* blocks,
			Diligent::IBuffer* input,
			Diligent::IBuffer* output,
			Diligent::IBuffer* records,
			Diligent::IBuffer* indirectArgs,
			uint32_t groupCount) {
			if(pipeline == nullptr || resources == nullptr || groupCount == 0 ||
				!BindFaceStreamBuildResources(
					resources, blocks, input, output, records, indirectArgs
				)) {
				return false;
			}
			Diligent::MapHelper<FaceStreamConstants> mapped(
				_context,
				_faceStreamConstants,
				Diligent::MAP_WRITE,
				Diligent::MAP_FLAG_DISCARD
			);
			if(!mapped) return false;
			*mapped = values;
			_context->SetPipelineState(pipeline);
			_context->CommitShaderResources(
				resources,
				Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION
			);
			_context->DispatchCompute(Diligent::DispatchComputeAttribs(
				groupCount, 1, 1
			));
			return true;
		};

		FaceStreamConstants constants;
		constants.ElementCount = blockCount;
		if(!dispatch(
			_faceCountPipeline,
			_faceCountResources,
			constants,
			_compactBackground.ExpandedBlocks,
			nullptr,
			_faceScratch[0],
			nullptr,
			nullptr,
			BackendDetails::DivideRoundUp(blockCount, 128U)
		)) return false;

		for(uint32_t levelIndex = 0;
			levelIndex < layout.LevelCount; levelIndex++) {
			const BackendDetails::FaceScanLevel& level =
				layout.Levels[levelIndex];
			const uint32_t outputIndex =
				FaceScanOutputBufferIndex(levelIndex);
			constants = {};
			constants.ElementCount = level.ElementCount;
			constants.InputOffset = level.ElementOffset;
			constants.OutputOffset = level.ElementOffset;
			constants.AuxOffset = levelIndex + 1U < layout.LevelCount
				? layout.Levels[levelIndex + 1U].ElementOffset
				: layout.RootTotalOffset;
			if(!dispatch(
				_faceScanPipeline,
				_faceScanResources,
				constants,
				nullptr,
				_faceScratch[1U - outputIndex],
				_faceScratch[outputIndex],
				nullptr,
				nullptr,
				BackendDetails::DivideRoundUp(
					level.RangeCount,
					FaceStreamDispatchThreads
				)
			)) return false;
		}

		for(uint32_t levelIndex = layout.LevelCount - 1U;
			levelIndex > 0; levelIndex--) {
			const uint32_t childIndex = levelIndex - 1U;
			const BackendDetails::FaceScanLevel& child =
				layout.Levels[childIndex];
			const BackendDetails::FaceScanLevel& parent =
				layout.Levels[levelIndex];
			const uint32_t childBuffer =
				FaceScanOutputBufferIndex(childIndex);
			const uint32_t parentBuffer =
				FaceScanOutputBufferIndex(levelIndex);
			constants = {};
			constants.ElementCount = child.ElementCount;
			constants.InputOffset = parent.ElementOffset;
			constants.OutputOffset = child.ElementOffset;
			if(!dispatch(
				_faceScanAddPipeline,
				_faceScanAddResources,
				constants,
				nullptr,
				_faceScratch[parentBuffer],
				_faceScratch[childBuffer],
				nullptr,
				nullptr,
				BackendDetails::DivideRoundUp(
					child.ElementCount,
					128U
				)
			)) return false;
		}

		constants = {};
		constants.ElementCount = blockCount;
		constants.Capacity = _compactBackground.FaceCapacity;
		if(!dispatch(
			_faceScatterPipeline,
			_faceScatterResources,
			constants,
			_compactBackground.ExpandedBlocks,
			_faceScratch[FaceScanOutputBufferIndex(0)],
			nullptr,
			_compactBackground.FaceRecords,
			nullptr,
			BackendDetails::DivideRoundUp(blockCount, 128U)
		)) return false;

		const uint32_t rootBuffer = FaceScanOutputBufferIndex(
			layout.LevelCount - 1U
		);
		constants = {};
		constants.InputOffset = layout.RootTotalOffset;
		constants.Capacity = _compactBackground.FaceCapacity;
		if(!dispatch(
			_faceArgsPipeline,
			_faceArgsResources,
			constants,
			nullptr,
			_faceScratch[rootBuffer],
			nullptr,
			nullptr,
			_compactBackground.FaceIndirectArgs,
			1
		)) return false;

		_compactBackground.FaceBlockCount = blockCount;
		_compactBackground.FaceReady = true;
		_optimizationStats.FaceStreamBuilds++;
		return true;
	}

	bool DiligentVoxelRenderer::RenderCompactCuboids(
		const FrameView& frame,
		bool& drewGeometry
	)
	{
		enum CompactRejectReason : size_t
		{
			InvalidPacket,
			InvalidStream,
			ObjectRingBusy,
			PersistentRingBusy,
			BufferAllocation,
			ResourceBinding,
			DrawOrConstantMap,
			QueryFailure,
			RejectReasonCount
		};
		static_assert(RejectReasonCount == 8);
		auto reject = [this](CompactRejectReason reason) {
			_compactFallbackFrames++;
			_compactFallbackReasons[(size_t)reason]++;
			if(_compactFallbackFrames == 1 ||
				_compactFallbackFrames % 600 == 0) {
				static constexpr const char* Names[RejectReasonCount] = {
					"invalid-packet", "invalid-stream", "object-ring-busy",
					"persistent-ring-busy", "buffer-allocation",
					"resource-binding", "draw-or-constant-map",
					"query-failure"
				};
				MessageManager::LogDiagnostic(
					"VoxelRenderer compact Cuboids fallback: reason=" +
					std::string(Names[(size_t)reason]) + ", total=" +
					std::to_string(_compactFallbackFrames) + "."
				);
			}
			RejectFallbackInDevelopment(
				_runtimeMode,
				"compact mesh renderer entered its legacy fallback"
			);
			return false;
		};
		drewGeometry = false;
		if(!_compactFeatureEnabled || _compactPipeline == nullptr ||
			_compactComputePipeline == nullptr ||
			_compactComputeConstants == nullptr || frame.CompactTiles == nullptr ||
			frame.CompactAssets == nullptr || frame.CompactColors == nullptr) {
			return false;
		}
		const CompactGpuTileFramePacket& packet = *frame.CompactTiles;
		const GpuTileAssetRegistrySnapshot& assets = *frame.CompactAssets;
		const GpuTileColorLookupSnapshot& colors = *frame.CompactColors;
		const GpuTileStreamPacket& background =
			packet.GetBackgroundStream();
		const auto validationStarted = std::chrono::steady_clock::now();
		const bool validateAssetContents =
			_compactValidatedAssetGeneration != assets.TableGeneration ||
			_compactValidatedAssetRevision !=
				assets.RegistryContentRevision;
		// The resolver publishes the stable BG as an immutable shared packet.
		// Rewalking every occurrence, reference, neighbor and co-spatial chain on
		// every OBJ-only frame was pure CPU overhead. Revalidate whenever either
		// the shared identity, a BG revision, or the asset table changes; dynamic
		// OBJ data remains fully validated every frame.
		const bool hasSharedBackground =
			packet.SharedBackground != nullptr;
		const bool validateBackgroundStream = !hasSharedBackground ||
			_compactValidatedBackground.get() !=
				packet.SharedBackground.get() ||
			_compactValidatedBackgroundTopologyRevision !=
				packet.BackgroundTopologyRevision ||
			_compactValidatedBackgroundGeometryRevision !=
				packet.BackgroundGeometryRevision ||
			_compactValidatedBackgroundAppearanceRevision !=
				packet.BackgroundAppearanceRevision ||
			_compactValidatedBackgroundAssetGeneration !=
				assets.TableGeneration ||
			_compactValidatedBackgroundAssetRevision !=
				assets.RegistryContentRevision;
		GpuTilePacketValidationContext validationContext;
		validationContext.ExpectedFrameNumber = frame.FrameNumber;
		validationContext.ExpectedResourceGeneration = 1;
		validationContext.ExpectedCaptureWidth = SnesVoxelFrame::Width;
		validationContext.MaximumCaptureHeight = SnesVoxelFrame::MaxHeight;
		validationContext.MaximumReferencesPerStream =
			(size_t)SnesVoxelFrame::PixelCount * 6;
		validationContext.ValidateAssetContents = validateAssetContents;
		validationContext.ValidateBackgroundStream =
			validateBackgroundStream;
		GpuTilePacketValidationError validationError =
			GpuTilePacketValidationError::None;
		if(!ValidateCompactGpuTilePacket(
			packet,
			assets,
			colors,
			validationContext,
			_compactValidationMasks,
			validationError
		)) {
			switch(validationError) {
				case GpuTilePacketValidationError::InvalidStream:
					return reject(InvalidStream);
				case GpuTilePacketValidationError::AllocationFailed:
					return reject(BufferAllocation);
				case GpuTilePacketValidationError::None:
				case GpuTilePacketValidationError::InvalidPacket:
				case GpuTilePacketValidationError::InvalidAsset:
					return reject(InvalidPacket);
			}
			return reject(InvalidPacket);
		}
		if(validateAssetContents) {
			_compactValidatedAssetGeneration = assets.TableGeneration;
			_compactValidatedAssetRevision =
				assets.RegistryContentRevision;
		}
		if(validateBackgroundStream) {
			_compactBackgroundValidationPasses++;
			if(hasSharedBackground) {
				_compactValidatedBackground = packet.SharedBackground;
				_compactValidatedBackgroundTopologyRevision =
					packet.BackgroundTopologyRevision;
				_compactValidatedBackgroundGeometryRevision =
					packet.BackgroundGeometryRevision;
				_compactValidatedBackgroundAppearanceRevision =
					packet.BackgroundAppearanceRevision;
				_compactValidatedBackgroundAssetGeneration =
					assets.TableGeneration;
				_compactValidatedBackgroundAssetRevision =
					assets.RegistryContentRevision;
			} else {
				_compactValidatedBackground.reset();
			}
		} else {
			_compactBackgroundValidationReuses++;
		}
		const uint64_t validationMicroseconds = (uint64_t)
			std::chrono::duration_cast<std::chrono::microseconds>(
				std::chrono::steady_clock::now() - validationStarted
			).count();
		_compactValidationMicroseconds += validationMicroseconds;
		_compactMaximumValidationMicroseconds = std::max(
			_compactMaximumValidationMicroseconds,
			validationMicroseconds
		);
		const auto prepareUploadStart = std::chrono::steady_clock::now();

		struct PendingBufferReplacement
		{
			Diligent::IBuffer** Destination = nullptr;
			uint64_t* Capacity = nullptr;
			Diligent::IBuffer* Created = nullptr;
			uint64_t NewCapacity = 0;
			uint32_t Group = 0;
		};
		std::array<PendingBufferReplacement, 10> pendingBuffers = {};
		size_t pendingBufferCount = 0;
		const char* failedBufferName = nullptr;
		const char* failedBufferStage = nullptr;
		uint64_t failedBufferRequired = 0;
		uint64_t failedBufferCapacity = 0;
		uint32_t failedBufferStride = 0;
		auto recordBufferFailure = [
			&failedBufferName,
			&failedBufferStage,
			&failedBufferRequired,
			&failedBufferCapacity,
			&failedBufferStride
		](const char* name, const char* stage, uint64_t required,
			uint64_t capacity, uint32_t stride) {
			failedBufferName = name;
			failedBufferStage = stage;
			failedBufferRequired = required;
			failedBufferCapacity = capacity;
			failedBufferStride = stride;
		};
			auto stageBuffer = [this, &pendingBuffers, &pendingBufferCount,
			&recordBufferFailure](
			Diligent::IBuffer*& destination,
			uint64_t& capacity,
			uint64_t required,
			uint32_t stride,
			const char* name,
			uint32_t group,
			bool dynamicDiscard,
			bool gpuWritable = false
		) {
			if(required == 0) required = stride;
			if(destination != nullptr && capacity >= required) {
				return true;
			}
			const uint64_t tier = ComputeCompactStructuredBufferCapacity(
				required,
				stride
			);
			if(tier == 0) {
				recordBufferFailure(
					name, "invalid-capacity", required, tier, stride
				);
				return false;
			}
			Diligent::BufferDesc description;
			description.Name = name;
			description.Size = tier;
			description.Usage = dynamicDiscard
				? Diligent::USAGE_DYNAMIC
				: Diligent::USAGE_DEFAULT;
			description.BindFlags = Diligent::BIND_SHADER_RESOURCE;
			if(gpuWritable) {
				description.BindFlags |= Diligent::BIND_UNORDERED_ACCESS;
			}
			description.CPUAccessFlags = dynamicDiscard
				? Diligent::CPU_ACCESS_WRITE
				: Diligent::CPU_ACCESS_NONE;
			description.Mode = Diligent::BUFFER_MODE_STRUCTURED;
			description.ElementByteStride = stride;
			Diligent::IBuffer* created = nullptr;
			_device->CreateBuffer(description, nullptr, &created);
			if(created == nullptr) {
				recordBufferFailure(
					name, "create-buffer", required, tier, stride
				);
				return false;
			}
			if(pendingBufferCount >= pendingBuffers.size()) {
				created->Release();
				recordBufferFailure(
					name, "transaction-capacity", required, tier, stride
				);
				return false;
			}
			pendingBuffers[pendingBufferCount++] = {
				&destination,
				&capacity,
				created,
				tier,
				group
			};
			return true;
		};
		auto releasePendingBuffers = [&pendingBuffers, &pendingBufferCount]() {
			for(size_t index = 0; index < pendingBufferCount; index++) {
				if(pendingBuffers[index].Created != nullptr) {
					pendingBuffers[index].Created->Release();
					pendingBuffers[index].Created = nullptr;
				}
			}
			pendingBufferCount = 0;
		};

		auto flattenReferences = [](
			const GpuTileStreamPacket& stream,
			std::vector<GpuVoxelRef>& flattened,
			uint32_t* bases,
			uint32_t* counts
		) {
			flattened.clear();
			flattened.reserve(stream.GetReferenceCount());
			for(uint32_t density = 0;
				density < GpuTileMaximumDensity; density++) {
				bases[density] = (uint32_t)flattened.size();
				counts[density] =
					(uint32_t)stream.RefsByDensity[density].size();
				flattened.insert(
					flattened.end(),
					stream.RefsByDensity[density].begin(),
					stream.RefsByDensity[density].end()
				);
			}
		};

		const bool bgTopologyChanged =
			_compactBackground.UploadedTopologyRevision !=
				packet.BackgroundTopologyRevision;
		const bool bgGeometryChanged = bgTopologyChanged ||
			_compactBackground.UploadedGeometryRevision !=
				packet.BackgroundGeometryRevision;
		const bool bgAppearanceChanged = bgGeometryChanged ||
			_compactBackground.UploadedAppearanceRevision !=
				packet.BackgroundAppearanceRevision;
		const bool hasCompactObjectCoverage =
			(packet.Coverage & GpuTileFrameCoverageObject) != 0;
		const bool sourceDepthHybrid = frame.ActiveVisibilityOrdering.Mode ==
			(uint32_t)VisibilityMode::SourceDepthHybrid;
		if(sourceDepthHybrid && !hasCompactObjectCoverage) {
			return reject(InvalidStream);
		}
		if(bgAppearanceChanged) {
			flattenReferences(
				background,
				_compactBackgroundReferences,
				_compactBackgroundRefBase,
				_compactBackgroundRefCount
			);
		}
		// The three slots are frame fences, not merely OBJ storage. Reserve one
		// for every compact frame so a future global asset/LUT replacement can
		// prove that all earlier BG and OBJ draws have completed without waiting.
		uint32_t objectSlotIndex = GpuTileInvalidOccurrence;
		for(uint32_t offset = 0;
			offset < std::size(_compactObjects); offset++) {
			const uint32_t candidate =
				(_compactObjectSlot + offset) %
					(uint32_t)std::size(_compactObjects);
			const CompactSlotAvailability availability =
				PollCompactObjectSlot(candidate);
			if(availability == CompactSlotAvailability::QueryFailure) {
				return reject(QueryFailure);
			}
			if(availability == CompactSlotAvailability::Available) {
				objectSlotIndex = candidate;
				_compactObjectSlot = (candidate + 1U) %
					(uint32_t)std::size(_compactObjects);
				break;
			}
		}
		if(objectSlotIndex == GpuTileInvalidOccurrence) {
			_compactBusyObjectSlotFrames++;
			return reject(ObjectRingBusy);
		}
		const bool updatesPersistentBuffers =
			_compactUploadedAssetGeneration != assets.TableGeneration ||
			_compactUploadedAssetRevision !=
				assets.RegistryContentRevision ||
			_compactUploadedColorRevision != colors.Revision;
		const bool colorLookupChanged =
			_compactUploadedColorRevision != colors.Revision;
		if(updatesPersistentBuffers) {
			for(uint32_t slotIndex = 0;
				slotIndex < std::size(_compactObjectFences); slotIndex++) {
				if(slotIndex != objectSlotIndex) {
					const CompactSlotAvailability availability =
						PollCompactObjectSlot(slotIndex);
					if(availability == CompactSlotAvailability::QueryFailure) {
						return reject(QueryFailure);
					}
					if(availability == CompactSlotAvailability::Busy) {
						_compactBusyObjectSlotFrames++;
						return reject(PersistentRingBusy);
					}
				}
			}
		}
		CompactStreamGpuSlot& objectSlot = _compactObjects[objectSlotIndex];
		flattenReferences(
			packet.Object,
			_compactObjectReferences,
			_compactObjectRefBase,
			_compactObjectRefCount
		);
		uint32_t backgroundOutputBase[GpuTileMaximumDensity] = {};
		uint32_t objectOutputBase[GpuTileMaximumDensity] = {};
		auto buildExpandedLayout = [](
			const uint32_t* referenceCounts,
			uint32_t* outputBases,
			uint32_t& total
		) {
			uint64_t running = 0;
			for(uint32_t density = 1;
				density <= GpuTileMaximumDensity; density++) {
				if(running > UINT32_MAX) return false;
				outputBases[density - 1] = (uint32_t)running;
				running += (uint64_t)referenceCounts[density - 1] *
					density * density;
			}
			if(running > UINT32_MAX) return false;
			total = (uint32_t)running;
			return true;
		};
		uint32_t backgroundExpandedCount = 0;
		uint32_t objectExpandedCount = 0;
		if(!buildExpandedLayout(
			_compactBackgroundRefCount,
			backgroundOutputBase,
			backgroundExpandedCount
		) || !buildExpandedLayout(
			_compactObjectRefCount,
			objectOutputBase,
			objectExpandedCount
		) || backgroundExpandedCount > MaxVoxelInstances ||
			objectExpandedCount > MaxVoxelInstances ||
			(uint64_t)backgroundExpandedCount + objectExpandedCount >
				MaxVoxelInstances) {
			// Density multiplies instance count quadratically. Reject an authored
			// combination that would exceed the same bounded full-scene budget as
			// the legacy path before allocating hundreds of MiB on the GPU.
			return reject(InvalidStream);
		}

		constexpr uint32_t GlobalBufferGroup = 0;
		constexpr uint32_t BackgroundBufferGroup = 1;
		constexpr uint32_t ObjectBufferGroup = 2;
		const bool allBuffersStaged =
			stageBuffer(
				_compactAssetHeaders,
				_compactAssetHeaderCapacityBytes,
				assets.Headers.size() * sizeof(GpuTileAssetHeader),
				sizeof(GpuTileAssetHeader),
				"SNES compact tile asset headers",
				GlobalBufferGroup,
				false
			) && stageBuffer(
				_compactDepths,
				_compactDepthCapacityBytes,
				assets.Depths.size() * sizeof(float),
				sizeof(float),
				"SNES compact tile depths",
				GlobalBufferGroup,
				false
			) && stageBuffer(
				_compactMaterials,
				_compactMaterialCapacityBytes,
				assets.Materials.size() * sizeof(uint32_t),
				sizeof(uint32_t),
				"SNES compact tile materials",
				GlobalBufferGroup,
				false
			) && stageBuffer(
				_compactColorLookup,
				_compactColorCapacityBytes,
				colors.Argb.size() * sizeof(uint32_t),
				sizeof(uint32_t),
				"SNES compact RGB555 color LUT",
				GlobalBufferGroup,
				false
			) && stageBuffer(
				_compactBackground.Occurrences,
				_compactBackground.OccurrenceCapacityBytes,
				background.Occurrences.size() * sizeof(GpuTileOccurrence),
				sizeof(GpuTileOccurrence),
				"SNES compact BG occurrences",
				BackgroundBufferGroup,
				true
			) && stageBuffer(
				_compactBackground.References,
				_compactBackground.ReferenceCapacityBytes,
				std::max<size_t>(1, background.GetReferenceCount()) *
					sizeof(GpuVoxelRef),
				sizeof(GpuVoxelRef),
				"SNES compact BG references",
				BackgroundBufferGroup,
				true
			) && stageBuffer(
				_compactBackground.ExpandedBlocks,
				_compactBackground.ExpandedCapacityBytes,
				(uint64_t)std::max<uint32_t>(
					1, backgroundExpandedCount
				) * sizeof(GpuVoxelInstance),
				sizeof(GpuVoxelInstance),
				"SNES compact expanded BG blocks",
				BackgroundBufferGroup,
				false,
				true
			) && (!hasCompactObjectCoverage || (stageBuffer(
				objectSlot.Occurrences,
				objectSlot.OccurrenceCapacityBytes,
				packet.Object.Occurrences.size() * sizeof(GpuTileOccurrence),
				sizeof(GpuTileOccurrence),
				"SNES compact OBJ occurrences",
				ObjectBufferGroup,
				false
			) && stageBuffer(
				objectSlot.References,
				objectSlot.ReferenceCapacityBytes,
				std::max<size_t>(1, packet.Object.GetReferenceCount()) *
					sizeof(GpuVoxelRef),
				sizeof(GpuVoxelRef),
				"SNES compact OBJ references",
				ObjectBufferGroup,
				false
			) && stageBuffer(
				objectSlot.ExpandedBlocks,
				objectSlot.ExpandedCapacityBytes,
				(uint64_t)std::max<uint32_t>(
					1, objectExpandedCount
				) * sizeof(GpuVoxelInstance),
				sizeof(GpuVoxelInstance),
				"SNES compact expanded OBJ blocks",
				ObjectBufferGroup,
				false,
				true
			)));
		if(!allBuffersStaged) {
			releasePendingBuffers();
			const uint64_t nextFallback = _compactFallbackFrames + 1;
			if(nextFallback == 1 || nextFallback % 600 == 0) {
				MessageManager::LogDiagnostic(
					"VoxelRenderer compact buffer allocation detail: name=" +
					std::string(failedBufferName != nullptr
						? failedBufferName : "unknown") +
					", stage=" +
					std::string(failedBufferStage != nullptr
						? failedBufferStage : "unknown") +
					", required=" +
					std::to_string(failedBufferRequired) +
					", capacity=" +
					std::to_string(failedBufferCapacity) +
					", stride=" +
					std::to_string(failedBufferStride) + "."
				);
			}
			return reject(BufferAllocation);
		}

		bool globalBuffersReplaced = false;
		bool bgBuffersReplaced = false;
		bool objBuffersReplaced = false;
		for(size_t index = 0; index < pendingBufferCount; index++) {
			globalBuffersReplaced |=
				pendingBuffers[index].Group == GlobalBufferGroup;
			bgBuffersReplaced |=
				pendingBuffers[index].Group == BackgroundBufferGroup;
			objBuffersReplaced |=
				pendingBuffers[index].Group == ObjectBufferGroup;
		}
		struct PendingResourceReplacement
		{
			Diligent::IShaderResourceBinding** Destination = nullptr;
			Diligent::IShaderResourceBinding* Created = nullptr;
		};
		std::array<PendingResourceReplacement, 8> pendingResources = {};
		size_t pendingResourceCount = 0;
		auto prospectiveBuffer = [
			&pendingBuffers,
			&pendingBufferCount
		](Diligent::IBuffer*& destination) {
			for(size_t index = 0; index < pendingBufferCount; index++) {
				if(pendingBuffers[index].Destination == &destination) {
					return pendingBuffers[index].Created;
				}
			}
			return destination;
		};
		auto releasePendingResources = [
			&pendingResources,
			&pendingResourceCount
		]() {
			for(size_t index = 0; index < pendingResourceCount; index++) {
				if(pendingResources[index].Created != nullptr) {
					pendingResources[index].Created->Release();
					pendingResources[index].Created = nullptr;
				}
			}
			pendingResourceCount = 0;
		};
		auto stageResources = [
			this,
			&prospectiveBuffer,
			&pendingResources,
			&pendingResourceCount
		](CompactStreamGpuSlot& slot) {
			if(pendingResourceCount + 2 > pendingResources.size()) return false;
			Diligent::IBuffer* occurrences =
				prospectiveBuffer(slot.Occurrences);
			Diligent::IBuffer* references =
				prospectiveBuffer(slot.References);
			Diligent::IBuffer* assetsBuffer =
				prospectiveBuffer(_compactAssetHeaders);
			Diligent::IBuffer* depthsBuffer =
				prospectiveBuffer(_compactDepths);
			Diligent::IBuffer* materialsBuffer =
				prospectiveBuffer(_compactMaterials);
			Diligent::IBuffer* colorsBuffer =
				prospectiveBuffer(_compactColorLookup);
			Diligent::IBuffer* expandedBlocks =
				prospectiveBuffer(slot.ExpandedBlocks);
			if(occurrences == nullptr || references == nullptr ||
				assetsBuffer == nullptr || depthsBuffer == nullptr ||
				materialsBuffer == nullptr || colorsBuffer == nullptr ||
				expandedBlocks == nullptr) {
				return false;
			}
			Diligent::IShaderResourceBinding* compute = nullptr;
			_compactComputePipeline->CreateShaderResourceBinding(
				&compute, true
			);
			if(compute == nullptr) return false;
			auto setCompute = [&](const char* name, auto* resource) {
				Diligent::IShaderResourceVariable* variable =
					compute->GetVariableByName(
						Diligent::SHADER_TYPE_COMPUTE, name
					);
				if(variable == nullptr) return false;
				variable->Set(resource);
				return true;
			};
			const bool computeComplete =
				setCompute("g_TileAssets",
					assetsBuffer->GetDefaultView(
						Diligent::BUFFER_VIEW_SHADER_RESOURCE)) &&
				setCompute("g_TileDepths",
					depthsBuffer->GetDefaultView(
						Diligent::BUFFER_VIEW_SHADER_RESOURCE)) &&
				setCompute("g_TileMaterials",
					materialsBuffer->GetDefaultView(
						Diligent::BUFFER_VIEW_SHADER_RESOURCE)) &&
				setCompute("g_TileOccurrences",
					occurrences->GetDefaultView(
						Diligent::BUFFER_VIEW_SHADER_RESOURCE)) &&
				setCompute("g_TileRefs",
					references->GetDefaultView(
						Diligent::BUFFER_VIEW_SHADER_RESOURCE)) &&
				setCompute("g_ColorLut",
					colorsBuffer->GetDefaultView(
						Diligent::BUFFER_VIEW_SHADER_RESOURCE)) &&
				setCompute("CompactComputeConstants",
					_compactComputeConstants) &&
				setCompute("g_CompactBlocksUav",
					expandedBlocks->GetDefaultView(
						Diligent::BUFFER_VIEW_UNORDERED_ACCESS));
			if(!computeComplete) {
				compute->Release();
				return false;
			}

			Diligent::IShaderResourceBinding* draw = nullptr;
			_compactPipeline->CreateShaderResourceBinding(&draw, true);
			if(draw == nullptr) {
				compute->Release();
				return false;
			}
			auto setDraw = [&](Diligent::SHADER_TYPE stage,
				const char* name, auto* resource) {
				Diligent::IShaderResourceVariable* variable =
					draw->GetVariableByName(stage, name);
				if(variable == nullptr) return false;
				variable->Set(resource);
				return true;
			};
			const bool drawComplete =
				setDraw(Diligent::SHADER_TYPE_VERTEX, "g_CompactBlocks",
					expandedBlocks->GetDefaultView(
						Diligent::BUFFER_VIEW_SHADER_RESOURCE)) &&
				setDraw(Diligent::SHADER_TYPE_VERTEX, "FrameConstants",
					_frameConstants) &&
				setDraw(Diligent::SHADER_TYPE_PIXEL, "FrameConstants",
					_frameConstants) &&
				(_emissionFlickerNoise == nullptr ||
					setDraw(Diligent::SHADER_TYPE_PIXEL,
						"g_EmissionFlickerNoise",
						_emissionFlickerNoise->GetDefaultView(
							Diligent::TEXTURE_VIEW_SHADER_RESOURCE))) &&
				(_emissionFlickerSampler == nullptr ||
					setDraw(Diligent::SHADER_TYPE_PIXEL,
						"g_EmissionFlickerSampler", _emissionFlickerSampler));
			if(!drawComplete) {
				draw->Release();
				compute->Release();
				return false;
			}
			pendingResources[pendingResourceCount++] = {
				&slot.ComputeResources,
				compute
			};
			pendingResources[pendingResourceCount++] = {
				&slot.DrawResources,
				draw
			};
			return true;
		};
		bool resourcesStaged = true;
		if(globalBuffersReplaced || bgBuffersReplaced ||
			_compactBackground.ComputeResources == nullptr ||
			_compactBackground.DrawResources == nullptr) {
			resourcesStaged = stageResources(_compactBackground);
		}
		for(CompactStreamGpuSlot& slot : _compactObjects) {
			const bool isCurrent = hasCompactObjectCoverage &&
				&slot == &objectSlot;
			const bool hasBuffers =
				prospectiveBuffer(slot.Occurrences) != nullptr ||
				prospectiveBuffer(slot.References) != nullptr ||
				prospectiveBuffer(slot.ExpandedBlocks) != nullptr;
			const bool needsResources =
				(globalBuffersReplaced && hasBuffers) ||
				(isCurrent && (objBuffersReplaced ||
					slot.ComputeResources == nullptr ||
					slot.DrawResources == nullptr));
			if(resourcesStaged && needsResources) {
				resourcesStaged = stageResources(slot);
			}
		}
		if(!resourcesStaged) {
			releasePendingResources();
			releasePendingBuffers();
			return reject(ResourceBinding);
		}
		// Buffer ownership and every SRB that points at a replaced buffer move as
		// one transaction. A failed SRB allocation above leaves the active set
		// untouched and usable by the legacy fallback.
		for(size_t index = 0; index < pendingResourceCount; index++) {
			if(*pendingResources[index].Destination != nullptr) {
				(*pendingResources[index].Destination)->Release();
				*pendingResources[index].Destination = nullptr;
			}
		}
		for(size_t index = 0; index < pendingBufferCount; index++) {
			PendingBufferReplacement& replacement = pendingBuffers[index];
			if(*replacement.Destination != nullptr) {
				(*replacement.Destination)->Release();
			}
			*replacement.Destination = replacement.Created;
			*replacement.Capacity = replacement.NewCapacity;
			replacement.Created = nullptr;
		}
		pendingBufferCount = 0;
		for(size_t index = 0; index < pendingResourceCount; index++) {
			*pendingResources[index].Destination =
				pendingResources[index].Created;
			pendingResources[index].Created = nullptr;
		}
		pendingResourceCount = 0;

		uint64_t uploadedBytes = 0;
		const bool fullAssetUpload = globalBuffersReplaced ||
			_compactUploadedAssetGeneration != assets.TableGeneration ||
			_compactUploadedHeaderRevisions.size() != assets.Headers.size();
		if(fullAssetUpload) {
			// Upload pointed-to blocks before the headers that publish their bases.
			// No draw is inserted inside this transaction.
			_context->UpdateBuffer(
				_compactDepths, 0,
				assets.Depths.size() * sizeof(float),
				assets.Depths.data(),
				Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION
			);
			_context->UpdateBuffer(
				_compactMaterials, 0,
				assets.Materials.size() * sizeof(uint32_t),
				assets.Materials.data(),
				Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION
			);
			_context->UpdateBuffer(
				_compactAssetHeaders, 0,
				assets.Headers.size() * sizeof(GpuTileAssetHeader),
				assets.Headers.data(),
				Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION
			);
			uploadedBytes +=
				assets.Headers.size() * sizeof(GpuTileAssetHeader) +
				assets.Depths.size() * sizeof(float) +
				assets.Materials.size() * sizeof(uint32_t);
			_compactUploadedHeaderRevisions.resize(assets.Headers.size());
			for(size_t index = 0; index < assets.Headers.size(); index++) {
				_compactUploadedHeaderRevisions[index] =
					assets.Headers[index].ContentRevision;
			}
		} else if(_compactUploadedAssetRevision !=
			assets.RegistryContentRevision) {
			_compactDirtyHeaderIndices.clear();
			_compactDirtyDepthBases.clear();
			_compactDirtyMaterialBases.clear();
			for(uint32_t index = 0; index < assets.Headers.size(); index++) {
				if(_compactUploadedHeaderRevisions[index] ==
					assets.Headers[index].ContentRevision) {
					continue;
				}
				_compactDirtyHeaderIndices.push_back(index);
				_compactDirtyDepthBases.push_back(
					assets.Headers[index].DepthBase
				);
				_compactDirtyMaterialBases.push_back(
					assets.Headers[index].MaterialBase
				);
			}
			auto uniqueBases = [](std::vector<uint32_t>& values) {
				std::sort(values.begin(), values.end());
				values.erase(
					std::unique(values.begin(), values.end()),
					values.end()
				);
			};
			uniqueBases(_compactDirtyDepthBases);
			uniqueBases(_compactDirtyMaterialBases);
			for(uint32_t base : _compactDirtyDepthBases) {
				_context->UpdateBuffer(
					_compactDepths,
					(uint64_t)base * sizeof(float),
					GpuTileAssetTexelCount * sizeof(float),
					assets.Depths.data() + base,
					Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION
				);
			}
			// Header/content revision is the publication point and is therefore
			// written only after every referenced 8x8 block is complete.
			for(uint32_t index : _compactDirtyHeaderIndices) {
				_context->UpdateBuffer(
					_compactAssetHeaders,
					(uint64_t)index * sizeof(GpuTileAssetHeader),
					sizeof(GpuTileAssetHeader),
					&assets.Headers[index],
					Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION
				);
				_compactUploadedHeaderRevisions[index] =
					assets.Headers[index].ContentRevision;
			}
			for(uint32_t base : _compactDirtyMaterialBases) {
				_context->UpdateBuffer(
					_compactMaterials,
					(uint64_t)base * sizeof(uint32_t),
					GpuTileAssetTexelCount * sizeof(uint32_t),
					assets.Materials.data() + base,
					Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION
				);
			}
			const uint64_t dirtyBytes =
				(uint64_t)_compactDirtyHeaderIndices.size() *
					sizeof(GpuTileAssetHeader) +
				(uint64_t)_compactDirtyDepthBases.size() *
					GpuTileAssetTexelCount * sizeof(float) +
				(uint64_t)_compactDirtyMaterialBases.size() *
					GpuTileAssetTexelCount * sizeof(uint32_t);
			uploadedBytes += dirtyBytes;
			_compactDirtyAssetRanges +=
				_compactDirtyHeaderIndices.size() +
				_compactDirtyDepthBases.size() +
				_compactDirtyMaterialBases.size();
		}
		_compactUploadedAssetGeneration = assets.TableGeneration;
		_compactUploadedAssetRevision = assets.RegistryContentRevision;
		if(_compactUploadedColorRevision != colors.Revision ||
			globalBuffersReplaced) {
			_context->UpdateBuffer(
				_compactColorLookup, 0,
				colors.Argb.size() * sizeof(uint32_t),
				colors.Argb.data(),
				Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION
			);
			uploadedBytes += colors.Argb.size() * sizeof(uint32_t);
			_compactUploadedColorRevision = colors.Revision;
		}

		if(bgGeometryChanged || bgBuffersReplaced) {
			if(!background.Occurrences.empty()) {
				Diligent::MapHelper<GpuTileOccurrence> mappedOccurrences(
					_context,
					_compactBackground.Occurrences,
					Diligent::MAP_WRITE,
					Diligent::MAP_FLAG_DISCARD
				);
				if(!mappedOccurrences) {
					return reject(DrawOrConstantMap);
				}
				std::memcpy(
					mappedOccurrences,
					background.Occurrences.data(),
					background.Occurrences.size() *
						sizeof(GpuTileOccurrence)
				);
				uploadedBytes += background.Occurrences.size() *
					sizeof(GpuTileOccurrence);
			}
		}
		if(bgAppearanceChanged || bgBuffersReplaced) {
			if(!bgAppearanceChanged) {
				flattenReferences(
					background,
					_compactBackgroundReferences,
					_compactBackgroundRefBase,
					_compactBackgroundRefCount
				);
			}
			if(!_compactBackgroundReferences.empty()) {
				Diligent::MapHelper<GpuVoxelRef> mappedReferences(
					_context,
					_compactBackground.References,
					Diligent::MAP_WRITE,
					Diligent::MAP_FLAG_DISCARD
				);
				if(!mappedReferences) {
					return reject(DrawOrConstantMap);
				}
				std::memcpy(
					mappedReferences,
					_compactBackgroundReferences.data(),
					_compactBackgroundReferences.size() *
						sizeof(GpuVoxelRef)
				);
				uploadedBytes += _compactBackgroundReferences.size() *
					sizeof(GpuVoxelRef);
			}
			_compactBackground.UploadedAppearanceRevision =
				packet.BackgroundAppearanceRevision;
		} else {
			_compactBgReuseFrames++;
		}
		_compactBackground.UploadedTopologyRevision =
			packet.BackgroundTopologyRevision;
		_compactBackground.UploadedGeometryRevision =
			packet.BackgroundGeometryRevision;

		if(hasCompactObjectCoverage && (
			objectSlot.UploadedFrameNumber != packet.FrameNumber ||
			objBuffersReplaced)) {
			if(!packet.Object.Occurrences.empty()) {
				_context->UpdateBuffer(
					objectSlot.Occurrences, 0,
					packet.Object.Occurrences.size() *
						sizeof(GpuTileOccurrence),
					packet.Object.Occurrences.data(),
					Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION
				);
				uploadedBytes += packet.Object.Occurrences.size() *
					sizeof(GpuTileOccurrence);
			}
			if(!_compactObjectReferences.empty()) {
				_context->UpdateBuffer(
					objectSlot.References, 0,
					_compactObjectReferences.size() * sizeof(GpuVoxelRef),
					_compactObjectReferences.data(),
					Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION
				);
				uploadedBytes += _compactObjectReferences.size() *
					sizeof(GpuVoxelRef);
			}
			objectSlot.UploadedFrameNumber = packet.FrameNumber;
		}

		if(_compactBackground.ComputeResources == nullptr ||
			_compactBackground.DrawResources == nullptr ||
			(hasCompactObjectCoverage &&
				(objectSlot.ComputeResources == nullptr ||
					objectSlot.DrawResources == nullptr))) {
			return reject(ResourceBinding);
		}
		const uint64_t prepareUploadMicroseconds = (uint64_t)
			std::chrono::duration_cast<std::chrono::microseconds>(
				std::chrono::steady_clock::now() - prepareUploadStart
			).count();
		_compactPrepareUploadMicroseconds += prepareUploadMicroseconds;
		_compactMaximumPrepareUploadMicroseconds = std::max(
			_compactMaximumPrepareUploadMicroseconds,
			prepareUploadMicroseconds
		);

		struct alignas(16) CompactComputeConstants
		{
			uint32_t Density = 1;
			uint32_t RefBase = 0;
			uint32_t ReferenceCount = 0;
			uint32_t OutputBase = 0;
			float CellSize[2] = { 1.0f, 1.0f };
			float GeometryScale = 1.0f;
			uint32_t AmbientOcclusionEnabled = 0;
		};
		const bool localAmbientOcclusionEnabled =
			frame.ActiveVisualEffects.GtaoEnabled != 0 &&
			std::isfinite(frame.ActiveVisualEffects.GtaoIntensity) &&
			frame.ActiveVisualEffects.GtaoIntensity > 0.0001f;
		auto expandStream = [
			&
		](CompactStreamGpuSlot& slot,
			const uint32_t* referenceBases,
			const uint32_t* referenceCounts,
			const uint32_t* outputBases,
			uint32_t expandedTotal,
			bool required) {
			if(!required) return true;
			_context->SetPipelineState(_compactComputePipeline);
			_context->CommitShaderResources(
				slot.ComputeResources,
				Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION
			);
			for(uint32_t density = 1;
				density <= GpuTileMaximumDensity; density++) {
				const uint64_t expandedCount = (uint64_t)
					referenceCounts[density - 1] * density * density;
				if(expandedCount == 0) continue;
				if(expandedCount > UINT32_MAX) return false;
				Diligent::MapHelper<CompactComputeConstants> constants(
					_context,
					_compactComputeConstants,
					Diligent::MAP_WRITE,
					Diligent::MAP_FLAG_DISCARD
				);
				if(!constants) return false;
				constants->Density = density;
				constants->RefBase = referenceBases[density - 1];
				constants->ReferenceCount =
					referenceCounts[density - 1];
				constants->OutputBase = outputBases[density - 1];
				constants->CellSize[0] =
					(float)frame.SourceWidth / packet.CaptureWidth;
				constants->CellSize[1] =
					(float)frame.SourceHeight / packet.CaptureHeight;
				constants->GeometryScale = std::min(
					constants->CellSize[0],
					constants->CellSize[1]
				);
				constants->AmbientOcclusionEnabled =
					localAmbientOcclusionEnabled ? 1U : 0U;
				Diligent::DispatchComputeAttribs dispatch(
					(Diligent::Uint32)((expandedCount + 63) / 64),
					1,
					1
				);
				_context->DispatchCompute(dispatch);
			}
			slot.ExpandedCount = expandedTotal;
			return true;
		};
		auto disableFaceStream = [&]() {
			RejectFallbackInDevelopment(
				_runtimeMode,
				"BG face stream failed and would use procedural block drawing"
			);
			_compactBackground.FaceReady = false;
			_faceStreamSupported = false;
			_optimizationStats.FaceStreamFallbacks++;
			if(!_faceStreamFailureLogged) {
				_faceStreamFailureLogged = true;
				MessageManager::LogDiagnostic(
					"VoxelRenderer BG face stream disabled after a bounded "
					"allocation, binding, dispatch, or indirect-draw setup "
					"failure; procedural block drawing remains active."
				);
			}
		};
		auto drawStream = [&](CompactStreamGpuSlot& slot, bool backgroundStream) {
			if(slot.ExpandedCount == 0) return true;
			const bool drawFaces = backgroundStream &&
				_faceStreamMode == FaceStreamMode::On &&
				_faceStreamSupported && slot.FaceReady &&
				!_directionalShadowFrameActive;
			if(_pathSurfaceActive) {
				if(drawFaces) {
					if(DrawEnhancedFaceStream(
						frame,
						slot.ExpandedBlocks,
						slot.FaceRecords,
						slot.FaceIndirectArgs
					)) {
						drewGeometry = true;
						_optimizationStats.FaceStreamDraws += 2;
						return true;
					}
					disableFaceStream();
				}
				if(!DrawEnhancedBlockStream(
					frame,
					slot.ExpandedBlocks,
					slot.ExpandedCount
				)) return false;
				drewGeometry = true;
				return true;
			}
			if(drawFaces) {
				bool resourcesReady = _compactFacePipeline != nullptr &&
					_compactFaceResources != nullptr &&
					slot.FaceRecords != nullptr &&
					slot.FaceIndirectArgs != nullptr;
				auto bind = [&](const char* name, Diligent::IBuffer* buffer) {
					if(!resourcesReady) return false;
					Diligent::IShaderResourceVariable* variable =
						_compactFaceResources->GetVariableByName(
							Diligent::SHADER_TYPE_VERTEX,
							name
						);
					Diligent::IBufferView* view = buffer != nullptr
						? buffer->GetDefaultView(
							Diligent::BUFFER_VIEW_SHADER_RESOURCE)
						: nullptr;
					if(variable == nullptr || view == nullptr) return false;
					variable->Set(
						view,
						Diligent::SET_SHADER_RESOURCE_FLAG_ALLOW_OVERWRITE
					);
					return true;
				};
				resourcesReady = resourcesReady &&
					bind("g_FaceBlocksRaster", slot.ExpandedBlocks) &&
					bind("g_FaceRecordsRaster", slot.FaceRecords);
				if(resourcesReady) {
					_context->SetPipelineState(_compactFacePipeline);
					_context->CommitShaderResources(
						_compactFaceResources,
						Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION
					);
					_context->DrawIndirect(Diligent::DrawIndirectAttribs(
						slot.FaceIndirectArgs,
						Diligent::DRAW_FLAG_VERIFY_ALL,
						1,
						0,
						sizeof(BackendDetails::FaceStreamIndirectArgs),
						Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION
					));
					drewGeometry = true;
					_optimizationStats.FaceStreamDraws++;
					return true;
				}
				disableFaceStream();
			}
			_context->SetPipelineState(_compactPipeline);
			_context->CommitShaderResources(
				slot.DrawResources,
				Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION
			);
			Diligent::DrawAttribs draw(
				36,
				Diligent::DRAW_FLAG_VERIFY_ALL,
				slot.ExpandedCount
			);
			_context->Draw(draw);
			drewGeometry = true;
			return true;
		};
		CompactGpuTimingSlot* gpuTiming =
			BeginCompactGpuTiming(packet.FrameNumber);
		const bool expandBackground = bgAppearanceChanged || colorLookupChanged ||
			globalBuffersReplaced || bgBuffersReplaced ||
			_compactBackground.ExpandedAppearanceRevision !=
				packet.BackgroundAppearanceRevision ||
			(localAmbientOcclusionEnabled &&
				!_compactBackground.AmbientOcclusionReady);
		const bool backgroundExpanded = expandStream(
			_compactBackground,
			_compactBackgroundRefBase,
			_compactBackgroundRefCount,
			backgroundOutputBase,
			backgroundExpandedCount,
			expandBackground
		);
		if(backgroundExpanded && expandBackground) {
			_compactBackground.ExpandedAppearanceRevision =
				packet.BackgroundAppearanceRevision;
			_compactBackground.AmbientOcclusionReady =
				localAmbientOcclusionEnabled;
			_optimizationStats.BackgroundExpansionPasses++;
		}
		if(backgroundExpanded && backgroundExpandedCount == 0) {
			// Do not carry a ready cache across an empty background. Reappearing
			// geometry must rebuild even if a malformed producer accidentally
			// reuses its previous revision tuple and block count.
			_compactBackground.FaceReady = false;
			_compactBackground.AmbientOcclusionReady = false;
			_compactBackground.FaceBlockCount = 0;
		}
		if(backgroundExpanded && backgroundExpandedCount != 0 &&
			_faceStreamSupported) {
			const bool rebuildFaceStream =
				!_compactBackground.FaceReady ||
				_compactBackground.FaceBlockCount != backgroundExpandedCount ||
				_compactBackground.FaceTopologyRevision !=
					packet.BackgroundTopologyRevision ||
				_compactBackground.FaceGeometryRevision !=
					packet.BackgroundGeometryRevision ||
				_compactBackground.FaceAssetGeneration !=
					assets.TableGeneration ||
				_compactBackground.FaceAssetRevision !=
					assets.RegistryContentRevision;
			if(rebuildFaceStream) {
				if(BuildBackgroundFaceStream(backgroundExpandedCount)) {
					_compactBackground.FaceTopologyRevision =
						packet.BackgroundTopologyRevision;
					_compactBackground.FaceGeometryRevision =
						packet.BackgroundGeometryRevision;
					_compactBackground.FaceAssetGeneration =
						assets.TableGeneration;
					_compactBackground.FaceAssetRevision =
						assets.RegistryContentRevision;
				} else {
					disableFaceStream();
				}
			} else {
				_optimizationStats.FaceStreamReuses++;
			}
		}
		const bool objectExpanded =
			!hasCompactObjectCoverage ||
			expandStream(
				objectSlot,
				_compactObjectRefBase,
				_compactObjectRefCount,
				objectOutputBase,
				objectExpandedCount,
				true
			);
		if(objectExpanded && hasCompactObjectCoverage &&
			objectExpandedCount != 0) {
			_optimizationStats.ObjectExpansionPasses++;
		}
		if(backgroundExpanded && objectExpanded && sourceDepthHybrid) {
			const SourceVisibilityBlockBatch batches[] = {
				{ _compactBackground.ExpandedBlocks,
					backgroundExpandedCount },
				{ objectSlot.ExpandedBlocks, objectExpandedCount }
			};
			const Diligent::Viewport visibilityViewport(
				(float)frame.ViewportX,
				(float)frame.ViewportY,
				(float)frame.ViewportWidth,
				(float)frame.ViewportHeight
			);
			if(!RunSourceVisibilityPrepass(
				frame,
				batches,
				std::size(batches),
				visibilityViewport
			)) return reject(DrawOrConstantMap);
			if(!_pathSurfaceActive) {
				Diligent::ITextureView* drawTarget =
					(_activeAntiAliasingSamples > 1 ||
						_activeInternalResolutionScale > 1)
						? _fxaaColorView
						: _renderTargetView;
				Diligent::ITextureView* renderTargets[] = { drawTarget };
				_context->SetRenderTargets(
					1,
					renderTargets,
					_depthView,
					Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION
				);
				const float rasterScale =
					(float)_activeInternalResolutionScale;
				const Diligent::Viewport rasterViewport(
					(float)frame.ViewportX * rasterScale,
					(float)frame.ViewportY * rasterScale,
					(float)frame.ViewportWidth * rasterScale,
					(float)frame.ViewportHeight * rasterScale
				);
				_context->SetViewports(
					1,
					&rasterViewport,
					_internalTargetWidth,
					_internalTargetHeight
				);
			}
		}
		if(_pathSurfaceActive) {
			MarkEnhancedGpuStage(EnhancedGpuStage::Expansion);
		}
		if(gpuTiming != nullptr && gpuTiming->RasterStatistics != nullptr &&
			_d3d11Context != nullptr) {
			_d3d11Context->Begin(gpuTiming->RasterStatistics);
			gpuTiming->RasterStatisticsActive = true;
		}
		const bool backgroundDrawSucceeded =
			backgroundExpanded && drawStream(_compactBackground, true);
		const bool objectDrawSucceeded = objectExpanded &&
			(!hasCompactObjectCoverage || drawStream(objectSlot, false));
		if(gpuTiming != nullptr && gpuTiming->RasterStatisticsActive &&
			_d3d11Context != nullptr) {
			_d3d11Context->End(gpuTiming->RasterStatistics);
			gpuTiming->RasterStatisticsActive = false;
		}
		EndCompactGpuTiming(gpuTiming);
		// The event query is placed after both streams. Reusing the matching
		// object ring slot is therefore non-blocking, and persistent BG/asset
		// edits can require all three events without ever waiting on the GPU.
		FinishCompactObjectSlot(objectSlotIndex);
		if(!backgroundDrawSucceeded || !objectDrawSucceeded) {
			return reject(DrawOrConstantMap);
		}
		_compactUploadFrames++;
		_compactUploadBytes += uploadedBytes;
		VoxelGeometryTelemetrySnapshot geometryTelemetry;
		bool geometryTelemetryReady = false;
		if(_gpuTelemetryEnabled && _compactUploadFrames % 600 == 0) {
			GpuTileExpansionSettings settings;
			settings.CellSizeX =
				(float)frame.SourceWidth / packet.CaptureWidth;
			settings.CellSizeY =
				(float)frame.SourceHeight / packet.CaptureHeight;
			settings.GeometryScale = std::min(
				settings.CellSizeX,
				settings.CellSizeY
			);
			settings.MaximumExpandedInstances = MaxVoxelInstances;
			std::vector<GpuVoxelInstance> expandedOracle;
			GpuTileExpansionStats expansionStats;
			if(ExpandGpuTileFrameReference(
				packet,
				assets,
				colors.Argb.data(),
				colors.Argb.size(),
				packet.ResourceGeneration,
				colors.Revision,
				settings,
				expandedOracle,
				expansionStats
			)) {
				VoxelGeometryTelemetryAccumulator accumulator(
					frame.FrameNumber
				);
				uint64_t backgroundVisibleFaces = 0;
				for(size_t index = 0; index < expandedOracle.size(); index++) {
					const GpuVoxelInstance& instance = expandedOracle[index];
					accumulator.RecordInputVoxel(instance.MaterialId);
					if(index < expansionStats.BackgroundInstanceCount) {
						backgroundVisibleFaces += CountVisibleVoxelFaces(
							instance.MaterialId
						);
					}
				}
				const uint64_t streamDraws =
					(backgroundExpandedCount != 0 ? 1U : 0U) +
					(objectExpandedCount != 0 ? 1U : 0U);
				const uint64_t rasterPasses = _pathSurfaceActive ? 2U : 1U;
				const bool faceRasterActive =
					_faceStreamMode == FaceStreamMode::On &&
					_faceStreamSupported && _compactBackground.FaceReady;
				const uint64_t backgroundVertices = faceRasterActive
					? backgroundVisibleFaces * 6ULL
					: (uint64_t)expansionStats.BackgroundInstanceCount * 36ULL;
				const uint64_t objectVertices =
					(uint64_t)expansionStats.ObjectInstanceCount * 36ULL;
				const uint64_t geometryBytes =
					expandedOracle.size() * sizeof(GpuVoxelInstance) +
					(faceRasterActive
						? backgroundVisibleFaces * sizeof(uint32_t)
						: 0ULL);
				accumulator.RecordEmission(
					(backgroundVertices + objectVertices) * rasterPasses,
					geometryBytes,
					streamDraws * rasterPasses
				);
				geometryTelemetry = accumulator.Snapshot();
				PublishVoxelGeometryTelemetry(geometryTelemetry);
				geometryTelemetryReady =
					geometryTelemetry.HasConsistentFaceAccounting();
			} else {
				MessageManager::LogDiagnostic(
					"VoxelRenderer geometry telemetry oracle unavailable: error=" +
					std::string(GpuTileExpansionErrorName(
						expansionStats.Error
					)) + "."
				);
			}
		}
		if(_compactUploadFrames % 600 == 0) {
			const uint64_t validationFrames =
				_compactBackgroundValidationPasses +
				_compactBackgroundValidationReuses;
			std::vector<uint32_t> gpuTimes(
				_compactGpuTimeUs.begin(),
				_compactGpuTimeUs.begin() + _compactGpuTimeSampleCount
			);
			std::sort(gpuTimes.begin(), gpuTimes.end());
			auto gpuPercentile = [&gpuTimes](size_t percent) {
				if(gpuTimes.empty()) return uint32_t(0);
				return gpuTimes[
					((gpuTimes.size() - 1) * percent) / 100
				];
			};
			const uint64_t allocatedCapacityBytes =
				_compactAssetHeaderCapacityBytes +
				_compactDepthCapacityBytes +
				_compactMaterialCapacityBytes +
				_compactColorCapacityBytes +
				_compactBackground.OccurrenceCapacityBytes +
				_compactBackground.ReferenceCapacityBytes +
				_compactBackground.ExpandedCapacityBytes +
				_compactBackground.FaceRecordCapacityBytes +
				(_compactBackground.FaceIndirectArgs != nullptr
					? sizeof(BackendDetails::FaceStreamIndirectArgs)
					: 0ULL) +
				_faceScratchCapacityBytes * 2ULL +
				std::accumulate(
					std::begin(_compactObjects),
					std::end(_compactObjects),
					uint64_t(0),
					[](uint64_t total, const CompactStreamGpuSlot& slot) {
						return total + slot.OccurrenceCapacityBytes +
							slot.ReferenceCapacityBytes +
							slot.ExpandedCapacityBytes;
					}
				);
			const uint64_t visibleReferences =
				background.GetReferenceCount() +
				packet.Object.GetReferenceCount();
			const uint64_t availableMaskCells =
				(background.Occurrences.size() +
					packet.Object.Occurrences.size()) * GpuTileCellCount;
			const uint64_t maskOccupancyBasisPoints =
				availableMaskCells == 0 ? 0 :
				visibleReferences * 10000 / availableMaskCells;
			const uint32_t compactDrawCalls =
				(backgroundExpandedCount != 0 ? 1U : 0U) +
				(objectExpandedCount != 0 ? 1U : 0U);
			uint64_t videoMemoryUsage = 0;
			uint64_t videoMemoryBudget = 0;
			IDXGIDevice* dxgiDevice = nullptr;
			IDXGIAdapter* adapter = nullptr;
			IDXGIAdapter3* adapter3 = nullptr;
			if(_d3d11Device != nullptr && SUCCEEDED(
				_d3d11Device->QueryInterface(
					__uuidof(IDXGIDevice),
					(void**)&dxgiDevice
				)
			) && dxgiDevice != nullptr &&
				SUCCEEDED(dxgiDevice->GetAdapter(&adapter)) &&
				adapter != nullptr && SUCCEEDED(adapter->QueryInterface(
					__uuidof(IDXGIAdapter3),
					(void**)&adapter3
				)) && adapter3 != nullptr) {
				DXGI_QUERY_VIDEO_MEMORY_INFO memory = {};
				if(SUCCEEDED(adapter3->QueryVideoMemoryInfo(
					0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &memory
				))) {
					videoMemoryUsage = memory.CurrentUsage;
					videoMemoryBudget = memory.Budget;
				}
			}
			if(adapter3 != nullptr) adapter3->Release();
			if(adapter != nullptr) adapter->Release();
			if(dxgiDevice != nullptr) dxgiDevice->Release();
			MessageManager::LogDiagnostic(
				"VoxelRenderer compact Cuboids telemetry: frames=" +
				std::to_string(_compactUploadFrames) +
				", uploaded=" + std::to_string(_compactUploadBytes) +
				", bgReused=" + std::to_string(_compactBgReuseFrames) +
				", bgValidation=full/skip " +
				std::to_string(_compactBackgroundValidationPasses) + "/" +
				std::to_string(_compactBackgroundValidationReuses) +
				", validationUs=avg/max " + std::to_string(
					validationFrames == 0 ? 0 :
					_compactValidationMicroseconds / validationFrames
				) + "/" + std::to_string(
					_compactMaximumValidationMicroseconds
				) +
				", fallbacks=" + std::to_string(_compactFallbackFrames) +
				"[packet=" + std::to_string(_compactFallbackReasons[0]) +
				" stream=" + std::to_string(_compactFallbackReasons[1]) +
				" objectRing=" + std::to_string(_compactFallbackReasons[2]) +
				" persistentRing=" + std::to_string(_compactFallbackReasons[3]) +
				" allocation=" + std::to_string(_compactFallbackReasons[4]) +
				" binding=" + std::to_string(_compactFallbackReasons[5]) +
				" draw=" + std::to_string(_compactFallbackReasons[6]) +
				" query=" + std::to_string(_compactFallbackReasons[7]) + "]" +
				", dirtyRanges=" +
				std::to_string(_compactDirtyAssetRanges) +
				", allocatedCapacity=" +
				std::to_string(allocatedCapacityBytes) +
				", legacyCapacity=" +
				std::to_string(_instanceBufferCapacity) +
				", frameRingBusy=" +
				std::to_string(_compactBusyObjectSlotFrames) +
				", queryFailures=" +
				std::to_string(_compactQueryFailures) +
				", prepareUploadUs=avg/" + std::to_string(
					_compactUploadFrames == 0 ? 0 :
					_compactPrepareUploadMicroseconds / _compactUploadFrames
				) + " max/" + std::to_string(
					_compactMaximumPrepareUploadMicroseconds
				) +
				", refsDensity=bg[" +
				std::to_string(_compactBackgroundRefCount[0]) + "," +
				std::to_string(_compactBackgroundRefCount[1]) + "," +
				std::to_string(_compactBackgroundRefCount[2]) + "," +
				std::to_string(_compactBackgroundRefCount[3]) + "] obj[" +
				std::to_string(_compactObjectRefCount[0]) + "," +
				std::to_string(_compactObjectRefCount[1]) + "," +
				std::to_string(_compactObjectRefCount[2]) + "," +
				std::to_string(_compactObjectRefCount[3]) + "]" +
				", maskOccupancyBp=" +
				std::to_string(maskOccupancyBasisPoints) +
				", drawCalls=" + std::to_string(compactDrawCalls) +
				", faceStream=build/reuse/fallback/draw " +
					std::to_string(_optimizationStats.FaceStreamBuilds) + "/" +
					std::to_string(_optimizationStats.FaceStreamReuses) + "/" +
					std::to_string(_optimizationStats.FaceStreamFallbacks) + "/" +
					std::to_string(_optimizationStats.FaceStreamDraws) +
				", faceBytes=records/scratch " +
					std::to_string(
						_compactBackground.FaceRecordCapacityBytes
					) + "/" + std::to_string(
						_faceScratchCapacityBytes * 2ULL
					) +
				", geometry=input/faces/culled/vertices/bytes/draws " +
					std::to_string(geometryTelemetryReady
						? geometryTelemetry.InputVoxels : 0) + "/" +
					std::to_string(geometryTelemetryReady
						? geometryTelemetry.VisibleFaces : 0) + "/" +
					std::to_string(geometryTelemetryReady
						? geometryTelemetry.CulledFaces : 0) + "/" +
					std::to_string(geometryTelemetryReady
						? geometryTelemetry.EmittedVertices : 0) + "/" +
					std::to_string(geometryTelemetryReady
						? geometryTelemetry.EmittedBytes : 0) + "/" +
					std::to_string(geometryTelemetryReady
						? geometryTelemetry.DrawCalls : 0) +
				", gpuUs=p50/" + std::to_string(gpuPercentile(50)) +
				" p95/" + std::to_string(gpuPercentile(95)) +
				" p99/" + std::to_string(gpuPercentile(99)) +
				" max/" +
				std::to_string(gpuTimes.empty() ? 0 : gpuTimes.back()) +
				", pipelineP95=vs/" + std::to_string(
					_compactVsInvocations.Percentile(95)
				) + " ps/" + std::to_string(
					_compactPsInvocations.Percentile(95)
				) + " iaPrimitives/" + std::to_string(
					_compactIaPrimitives.Percentile(95)
				) + " clipperPrimitives/" + std::to_string(
					_compactClipperPrimitives.Percentile(95)
				) +
				", localVideoMemory=" + std::to_string(videoMemoryUsage) +
				"/" + std::to_string(videoMemoryBudget) +
				", assetBytes=" + std::to_string(
					assets.Headers.size() * sizeof(GpuTileAssetHeader) +
					assets.Depths.size() * sizeof(float) +
					assets.Materials.size() * sizeof(uint32_t)
				) +
				", gtaoPasses=" + std::to_string(
					_optimizationStats.GtaoPasses
				) +
				", enhancedFallbacks=" + std::to_string(
					_optimizationStats.EnhancedFallbacks
				) + "."
			);
		}
		return true;
	}
}
