#include "GpuTileAssetRegistry.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
#include <map>
#include <mutex>
#include <new>
#include <unordered_map>

namespace
{
	using namespace VoxelRenderer;

	constexpr uint64_t HashOffset = 1469598103934665603ULL;
	constexpr uint64_t HashPrime = 1099511628211ULL;

	void HashByte(uint64_t& hash, uint8_t value)
	{
		hash ^= value;
		hash *= HashPrime;
	}

	template<typename T>
	void HashUnsigned(uint64_t& hash, T value)
	{
		static_assert(std::is_unsigned<T>::value, "Hash input must be unsigned");
		for(size_t index = 0; index < sizeof(T); index++) {
			HashByte(hash, (uint8_t)(value >> (index * 8)));
		}
	}

	uint32_t FloatBits(float value)
	{
		if(value == 0.0f) {
			return 0;
		}
		uint32_t result = 0;
		std::memcpy(&result, &value, sizeof(result));
		return result;
	}

	float NormalizeZero(float value)
	{
		return value == 0.0f ? 0.0f : value;
	}

	void HashFloat(uint64_t& hash, float value)
	{
		HashUnsigned(hash, FloatBits(value));
	}

	uint64_t HashDepths(const std::array<float, GpuTileAssetTexelCount>& values)
	{
		uint64_t hash = HashOffset;
		HashUnsigned(hash, (uint32_t)0x44505448U);
		for(float value : values) {
			HashFloat(hash, value);
		}
		return hash;
	}

	uint64_t HashMaterials(
		const std::array<uint32_t, GpuTileAssetTexelCount>& values
	)
	{
		uint64_t hash = HashOffset;
		HashUnsigned(hash, (uint32_t)0x4D41544CU);
		for(uint32_t value : values) {
			HashUnsigned(hash, value);
		}
		return hash;
	}

	uint64_t HashExtension(uint32_t version, const std::vector<uint8_t>& payload)
	{
		uint64_t hash = HashOffset;
		HashUnsigned(hash, (uint32_t)0x4558544EU);
		HashUnsigned(hash, version);
		HashUnsigned(hash, (uint64_t)payload.size());
		for(uint8_t value : payload) {
			HashByte(hash, value);
		}
		return hash;
	}

	struct NormalizedAssetScalars
	{
		uint32_t Flags = 0;
		uint32_t Density = 1;
		float OffsetX = 0.0f;
		float OffsetY = 0.0f;
		float OffsetZ = 0.0f;
		float Displace = 0.0f;
		float Weight = 0.0f;
		float DepthMultiplier = 1.0f;
		float Randomness = 0.0f;

		bool operator==(const NormalizedAssetScalars& right) const
		{
			return
				Flags == right.Flags && Density == right.Density &&
				FloatBits(OffsetX) == FloatBits(right.OffsetX) &&
				FloatBits(OffsetY) == FloatBits(right.OffsetY) &&
				FloatBits(OffsetZ) == FloatBits(right.OffsetZ) &&
				FloatBits(Displace) == FloatBits(right.Displace) &&
				FloatBits(Weight) == FloatBits(right.Weight) &&
				FloatBits(DepthMultiplier) == FloatBits(right.DepthMultiplier) &&
				FloatBits(Randomness) == FloatBits(right.Randomness);
		}
	};

	uint64_t HashAsset(
		uint32_t depthIndex,
		uint32_t materialIndex,
		uint32_t extensionIndex,
		const NormalizedAssetScalars& scalars
	)
	{
		uint64_t hash = HashOffset;
		HashUnsigned(hash, GpuTileAssetLayoutVersion);
		HashUnsigned(hash, depthIndex);
		HashUnsigned(hash, materialIndex);
		HashUnsigned(hash, extensionIndex);
		HashUnsigned(hash, scalars.Flags);
		HashUnsigned(hash, scalars.Density);
		HashFloat(hash, scalars.OffsetX);
		HashFloat(hash, scalars.OffsetY);
		HashFloat(hash, scalars.OffsetZ);
		HashFloat(hash, scalars.Displace);
		HashFloat(hash, scalars.Weight);
		HashFloat(hash, scalars.DepthMultiplier);
		HashFloat(hash, scalars.Randomness);
		return hash;
	}

	uint64_t HashSourceBinding(
		uint64_t assetHash,
		const GpuTileSourceTemplate& value,
		bool usesDefault
	)
	{
		uint64_t hash = HashOffset;
		HashUnsigned(hash, assetHash);
		HashFloat(hash, value.PivotX);
		HashFloat(hash, value.PivotY);
		HashFloat(hash, value.PivotRotation);
		HashUnsigned(hash, value.RandomSeed);
		HashUnsigned(hash, value.ModelAssetId);
		HashUnsigned(hash, value.Flags);
		HashUnsigned(hash, value.Reserved);
		HashUnsigned(hash, (uint32_t)(usesDefault ? 1 : 0));
		return hash;
	}

	bool SourceTemplateEqual(
		const GpuTileSourceTemplate& left,
		const GpuTileSourceTemplate& right
	)
	{
		return
			FloatBits(left.PivotX) == FloatBits(right.PivotX) &&
			FloatBits(left.PivotY) == FloatBits(right.PivotY) &&
			FloatBits(left.PivotRotation) == FloatBits(right.PivotRotation) &&
			left.RandomSeed == right.RandomSeed &&
			left.ModelAssetId == right.ModelAssetId &&
			left.Flags == right.Flags && left.Reserved == right.Reserved;
	}

	template<typename Map>
	void RemoveHashIndex(Map& map, uint64_t hash, uint32_t index)
	{
		auto range = map.equal_range(hash);
		for(auto item = range.first; item != range.second; ++item) {
			if(item->second == index) {
				map.erase(item);
				return;
			}
		}
	}

	size_t GrowTier(size_t current, size_t required, size_t maximum)
	{
		if(required > maximum) {
			return 0;
		}
		size_t tier = std::max<size_t>(1, current);
		while(tier < required) {
			if(tier > maximum / 2) {
				tier = maximum;
				break;
			}
			tier *= 2;
		}
		return tier >= required ? tier : 0;
	}

	uint64_t RetireAfter(uint64_t frameSerial, uint32_t framesInFlight)
	{
		return frameSerial >
			std::numeric_limits<uint64_t>::max() - framesInFlight
			? std::numeric_limits<uint64_t>::max()
			: frameSerial + framesInFlight;
	}
}

namespace VoxelRenderer
{
	struct GpuTileAssetRegistry::Implementation
	{
		struct DepthBlock
		{
			std::array<float, GpuTileAssetTexelCount> Values = {};
			uint64_t Hash = 0;
			uint64_t RetireSerial = 0;
			uint32_t RefCount = 0;
			bool Active = false;
			bool Retired = false;
		};

		struct MaterialBlock
		{
			std::array<uint32_t, GpuTileAssetTexelCount> Values = {};
			uint64_t Hash = 0;
			uint64_t RetireSerial = 0;
			uint32_t RefCount = 0;
			bool Active = false;
			bool Retired = false;
		};

		struct ExtensionBlock
		{
			uint32_t Version = 0;
			std::vector<uint8_t> Payload;
			uint64_t Hash = 0;
			uint64_t RetireSerial = 0;
			uint32_t RefCount = 0;
			bool Active = false;
			bool Retired = false;
		};

		struct AssetSlot
		{
			GpuTileAssetHeader Header = {};
			NormalizedAssetScalars Scalars = {};
			uint64_t Hash = 0;
			uint32_t DepthIndex = 0;
			uint32_t MaterialIndex = 0;
			uint32_t ExtensionIndex = GpuTileNoExtension;
			uint32_t RefCount = 0;
			uint64_t RetireSerial = 0;
			bool Active = false;
			bool Retired = false;
			bool DefaultSlot = false;
		};

		mutable std::mutex Mutex;
		GpuTileAssetRegistryLimits Limits;
		bool Initialized = false;
		uint64_t TableGeneration = 0;
		uint64_t ContentRevision = 0;
		uint64_t LastMutationFrameSerial = 0;
		uint64_t LastCompletedFrameSerial = 0;
		size_t AssetTier = 0;
		size_t DepthTier = 0;
		size_t MaterialTier = 0;
		size_t ExtensionTier = 0;

		std::vector<AssetSlot> Assets;
		std::vector<DepthBlock> DepthBlocks;
		std::vector<MaterialBlock> MaterialBlocks;
		std::vector<ExtensionBlock> Extensions;
		std::vector<uint32_t> FreeAssets;
		std::vector<uint32_t> FreeDepthBlocks;
		std::vector<uint32_t> FreeMaterialBlocks;
		std::vector<uint32_t> FreeExtensions;
		std::unordered_multimap<uint64_t, uint32_t> DepthHashes;
		std::unordered_multimap<uint64_t, uint32_t> MaterialHashes;
		std::unordered_multimap<uint64_t, uint32_t> ExtensionHashes;
		std::unordered_multimap<uint64_t, uint32_t> AssetHashes;
		std::map<GpuTileSourceKey, GpuTileSourceBinding> Sources;
		GpuTileAssetRegistryStats Counters;

		explicit Implementation(GpuTileAssetRegistryLimits limits)
			: Limits(std::move(limits))
		{
		}

		uint32_t NextHeaderRevision()
		{
			ContentRevision++;
			if(ContentRevision == 0) {
				ContentRevision = 1;
			}
			uint32_t revision = (uint32_t)ContentRevision;
			return revision == 0 ? 1 : revision;
		}

		void AdvanceTableGeneration()
		{
			TableGeneration++;
			if(TableGeneration == 0) {
				TableGeneration = 1;
			}
			for(auto& source : Sources) {
				source.second.Asset.TableGeneration = TableGeneration;
			}
		}

		bool ValidateFrameSerial(
			uint64_t frameSerial,
			GpuTileAssetRegistryError& error
		)
		{
			if(frameSerial < LastMutationFrameSerial ||
				frameSerial <= LastCompletedFrameSerial) {
				error = GpuTileAssetRegistryError::FrameSerialRegression;
				Counters.RejectedOperations++;
				return false;
			}
			return true;
		}

		bool ValidateDescription(
			const GpuTileAssetDescription& input,
			GpuTileAssetDescription& normalized,
			NormalizedAssetScalars& scalars,
			GpuTileAssetRegistryError& error
		) const
		{
			if((input.Flags & ~GpuTileAssetKnownFlags) != 0) {
				error = GpuTileAssetRegistryError::InvalidFlags;
				return false;
			}
			if(input.Density < Limits.MinimumDensity ||
				input.Density > Limits.MaximumDensity) {
				error = GpuTileAssetRegistryError::InvalidDensity;
				return false;
			}
			const float scalarValues[] = {
				input.OffsetX, input.OffsetY, input.OffsetZ,
				input.Displace, input.Weight, input.DepthMultiplier,
				input.Randomness
			};
			for(float value : scalarValues) {
				if(!std::isfinite(value) ||
					std::abs(value) > Limits.MaximumAbsoluteScalar) {
					error = GpuTileAssetRegistryError::InvalidScalar;
					return false;
				}
			}
			if(input.DepthMultiplier <= 0.0f || input.Weight < 0.0f ||
				input.Randomness < 0.0f ||
				input.Randomness > Limits.MaximumRandomness) {
				error = GpuTileAssetRegistryError::InvalidScalar;
				return false;
			}
			for(float depth : input.Depths) {
				const float resolved = depth * input.DepthMultiplier + input.Weight;
				if(!std::isfinite(depth) || depth <= 0.0f ||
					depth > Limits.MaximumDepth || !std::isfinite(resolved) ||
					resolved <= 0.0f || resolved > Limits.MaximumDepth) {
					error = GpuTileAssetRegistryError::InvalidDepth;
					return false;
				}
			}
			if(input.ExtensionPayload.size() >
				Limits.MaximumExtensionPayloadBytes) {
				error = GpuTileAssetRegistryError::ExtensionPayloadLimitExceeded;
				return false;
			}
			if(input.ExtensionVersion == 0) {
				if(!input.ExtensionPayload.empty()) {
					error = GpuTileAssetRegistryError::UnsupportedExtension;
					return false;
				}
			} else if(std::find(
				Limits.SupportedExtensionVersions.begin(),
				Limits.SupportedExtensionVersions.end(),
				input.ExtensionVersion
			) == Limits.SupportedExtensionVersions.end()) {
				error = GpuTileAssetRegistryError::UnsupportedExtension;
				return false;
			}

			normalized = input;
			for(float& depth : normalized.Depths) {
				depth = NormalizeZero(depth);
			}
			normalized.OffsetX = NormalizeZero(input.OffsetX);
			normalized.OffsetY = NormalizeZero(input.OffsetY);
			normalized.OffsetZ = NormalizeZero(input.OffsetZ);
			normalized.Displace = NormalizeZero(input.Displace);
			normalized.Weight = NormalizeZero(input.Weight);
			normalized.DepthMultiplier = NormalizeZero(input.DepthMultiplier);
			normalized.Randomness = NormalizeZero(input.Randomness);
			scalars.Flags = input.Flags;
			scalars.Density = input.Density;
			scalars.OffsetX = normalized.OffsetX;
			scalars.OffsetY = normalized.OffsetY;
			scalars.OffsetZ = normalized.OffsetZ;
			scalars.Displace = normalized.Displace;
			scalars.Weight = normalized.Weight;
			scalars.DepthMultiplier = normalized.DepthMultiplier;
			scalars.Randomness = normalized.Randomness;
			error = GpuTileAssetRegistryError::None;
			return true;
		}

		bool NormalizeSourceTemplate(
			const GpuTileSourceTemplate& input,
			GpuTileSourceTemplate& output,
			GpuTileAssetRegistryError& error
		) const
		{
			const float values[] = {
				input.PivotX, input.PivotY, input.PivotRotation
			};
			for(float value : values) {
				if(!std::isfinite(value) ||
					std::abs(value) > Limits.MaximumAbsoluteScalar) {
					error = GpuTileAssetRegistryError::InvalidSourceTemplate;
					return false;
				}
			}
			output = input;
			output.PivotX = NormalizeZero(output.PivotX);
			output.PivotY = NormalizeZero(output.PivotY);
			output.PivotRotation = NormalizeZero(output.PivotRotation);
			error = GpuTileAssetRegistryError::None;
			return true;
		}

		size_t ResidentPayloadBytes() const
		{
			size_t extensionBytes = 0;
			for(const ExtensionBlock& extension : Extensions) {
				extensionBytes += sizeof(GpuTileExtensionRecord) +
					extension.Payload.size();
			}
			return Assets.size() * sizeof(GpuTileAssetHeader) +
				DepthBlocks.size() * GpuTileAssetTexelCount * sizeof(float) +
				MaterialBlocks.size() * GpuTileAssetTexelCount * sizeof(uint32_t) +
				extensionBytes;
		}

		bool CheckResidentGrowth(
			size_t bytes,
			GpuTileAssetRegistryError& error
		) const
		{
			const size_t current = ResidentPayloadBytes();
			if(bytes > Limits.MaximumResidentPayloadBytes ||
				current > Limits.MaximumResidentPayloadBytes - bytes) {
				error = GpuTileAssetRegistryError::ResidentByteBudgetExceeded;
				return false;
			}
			return true;
		}

		bool EnsureAssetTier(size_t required, bool& structural)
		{
			if(required <= AssetTier) {
				return true;
			}
			const size_t tier = GrowTier(AssetTier, required, Limits.MaximumAssets);
			if(tier == 0) {
				return false;
			}
			Assets.reserve(tier);
			AssetTier = tier;
			structural = true;
			return true;
		}

		bool EnsureDepthTier(size_t required, bool& structural)
		{
			if(required <= DepthTier) {
				return true;
			}
			const size_t tier = GrowTier(DepthTier, required, Limits.MaximumDepthBlocks);
			if(tier == 0) {
				return false;
			}
			DepthBlocks.reserve(tier);
			DepthTier = tier;
			structural = true;
			return true;
		}

		bool EnsureMaterialTier(size_t required, bool& structural)
		{
			if(required <= MaterialTier) {
				return true;
			}
			const size_t tier = GrowTier(MaterialTier, required, Limits.MaximumMaterialBlocks);
			if(tier == 0) {
				return false;
			}
			MaterialBlocks.reserve(tier);
			MaterialTier = tier;
			structural = true;
			return true;
		}

		bool FindDepth(
			const std::array<float, GpuTileAssetTexelCount>& values,
			uint64_t hash,
			uint32_t& output
		)
		{
			auto range = DepthHashes.equal_range(hash);
			for(auto item = range.first; item != range.second; ++item) {
				if(item->second >= DepthBlocks.size() ||
					!DepthBlocks[item->second].Active) {
					continue;
				}
				Counters.HashCandidatesCompared++;
				if(DepthBlocks[item->second].Values == values) {
					output = item->second;
					return true;
				}
				Counters.HashCollisionsDetected++;
			}
			return false;
		}

		bool FindMaterial(
			const std::array<uint32_t, GpuTileAssetTexelCount>& values,
			uint64_t hash,
			uint32_t& output
		)
		{
			auto range = MaterialHashes.equal_range(hash);
			for(auto item = range.first; item != range.second; ++item) {
				if(item->second >= MaterialBlocks.size() ||
					!MaterialBlocks[item->second].Active) {
					continue;
				}
				Counters.HashCandidatesCompared++;
				if(MaterialBlocks[item->second].Values == values) {
					output = item->second;
					return true;
				}
				Counters.HashCollisionsDetected++;
			}
			return false;
		}

		bool FindExtension(
			uint32_t version,
			const std::vector<uint8_t>& payload,
			uint64_t hash,
			uint32_t& output
		)
		{
			if(version == 0) {
				output = GpuTileNoExtension;
				return true;
			}
			auto range = ExtensionHashes.equal_range(hash);
			for(auto item = range.first; item != range.second; ++item) {
				if(item->second >= Extensions.size() ||
					!Extensions[item->second].Active) {
					continue;
				}
				Counters.HashCandidatesCompared++;
				const ExtensionBlock& candidate = Extensions[item->second];
				if(candidate.Version == version && candidate.Payload == payload) {
					output = item->second;
					return true;
				}
				Counters.HashCollisionsDetected++;
			}
			return false;
		}

		bool AssetEquals(
			const AssetSlot& asset,
			uint32_t depthIndex,
			uint32_t materialIndex,
			uint32_t extensionIndex,
			const NormalizedAssetScalars& scalars
		) const
		{
			return asset.Active && asset.DepthIndex == depthIndex &&
				asset.MaterialIndex == materialIndex &&
				asset.ExtensionIndex == extensionIndex &&
				asset.Scalars == scalars;
		}

		bool FindAsset(
			uint64_t hash,
			uint32_t depthIndex,
			uint32_t materialIndex,
			uint32_t extensionIndex,
			const NormalizedAssetScalars& scalars,
			uint32_t& output
		)
		{
			auto range = AssetHashes.equal_range(hash);
			for(auto item = range.first; item != range.second; ++item) {
				if(item->second == 0 || item->second >= Assets.size() ||
					!Assets[item->second].Active) {
					continue;
				}
				Counters.HashCandidatesCompared++;
				if(AssetEquals(
					Assets[item->second], depthIndex, materialIndex,
					extensionIndex, scalars
				)) {
					output = item->second;
					return true;
				}
				Counters.HashCollisionsDetected++;
			}
			return false;
		}

		bool AcquireDepth(
			const std::array<float, GpuTileAssetTexelCount>& values,
			uint64_t hash,
			bool& structural,
			uint32_t& output,
			GpuTileAssetRegistryError& error
		)
		{
			if(FindDepth(values, hash, output)) {
				DepthBlocks[output].RefCount++;
				Counters.DepthDeduplicationHits++;
				return true;
			}
			if(DepthBlocks.size() >= Limits.MaximumDepthBlocks &&
				FreeDepthBlocks.empty()) {
				error = GpuTileAssetRegistryError::DepthBlockLimitExceeded;
				return false;
			}
			if(FreeDepthBlocks.empty()) {
				const size_t bytes = GpuTileAssetTexelCount * sizeof(float);
				if(!CheckResidentGrowth(bytes, error)) {
					return false;
				}
				if(!EnsureDepthTier(DepthBlocks.size() + 1, structural)) {
					error = GpuTileAssetRegistryError::DepthBlockLimitExceeded;
					return false;
				}
				output = (uint32_t)DepthBlocks.size();
				DepthBlocks.emplace_back();
			} else {
				output = FreeDepthBlocks.back();
				FreeDepthBlocks.pop_back();
				RemoveHashIndex(DepthHashes, DepthBlocks[output].Hash, output);
			}
			DepthBlock& block = DepthBlocks[output];
			block.Values = values;
			block.Hash = hash;
			block.RefCount = 1;
			block.Active = true;
			block.Retired = false;
			block.RetireSerial = 0;
			DepthHashes.emplace(hash, output);
			return true;
		}

		bool AcquireMaterial(
			const std::array<uint32_t, GpuTileAssetTexelCount>& values,
			uint64_t hash,
			bool& structural,
			uint32_t& output,
			GpuTileAssetRegistryError& error
		)
		{
			if(FindMaterial(values, hash, output)) {
				MaterialBlocks[output].RefCount++;
				Counters.MaterialDeduplicationHits++;
				return true;
			}
			if(MaterialBlocks.size() >= Limits.MaximumMaterialBlocks &&
				FreeMaterialBlocks.empty()) {
				error = GpuTileAssetRegistryError::MaterialBlockLimitExceeded;
				return false;
			}
			if(FreeMaterialBlocks.empty()) {
				const size_t bytes = GpuTileAssetTexelCount * sizeof(uint32_t);
				if(!CheckResidentGrowth(bytes, error)) {
					return false;
				}
				if(!EnsureMaterialTier(MaterialBlocks.size() + 1, structural)) {
					error = GpuTileAssetRegistryError::MaterialBlockLimitExceeded;
					return false;
				}
				output = (uint32_t)MaterialBlocks.size();
				MaterialBlocks.emplace_back();
			} else {
				output = FreeMaterialBlocks.back();
				FreeMaterialBlocks.pop_back();
				RemoveHashIndex(MaterialHashes, MaterialBlocks[output].Hash, output);
			}
			MaterialBlock& block = MaterialBlocks[output];
			block.Values = values;
			block.Hash = hash;
			block.RefCount = 1;
			block.Active = true;
			block.Retired = false;
			block.RetireSerial = 0;
			MaterialHashes.emplace(hash, output);
			return true;
		}

		bool AcquireExtension(
			uint32_t version,
			const std::vector<uint8_t>& payload,
			uint64_t hash,
			bool& structural,
			uint32_t& output,
			GpuTileAssetRegistryError& error
		)
		{
			if(version == 0) {
				output = GpuTileNoExtension;
				return true;
			}
			if(FindExtension(version, payload, hash, output)) {
				Extensions[output].RefCount++;
				Counters.ExtensionDeduplicationHits++;
				return true;
			}
			if(Extensions.size() >= Limits.MaximumExtensions &&
				FreeExtensions.empty()) {
				error = GpuTileAssetRegistryError::ExtensionLimitExceeded;
				return false;
			}
			size_t oldPayloadSize = 0;
			if(!FreeExtensions.empty()) {
				oldPayloadSize = Extensions[FreeExtensions.back()].Payload.size();
			}
			size_t totalPayload = 0;
			for(const ExtensionBlock& extension : Extensions) {
				totalPayload += extension.Payload.size();
			}
			if(totalPayload - oldPayloadSize >
				Limits.MaximumExtensionPayloadBytes - payload.size()) {
				error = GpuTileAssetRegistryError::ExtensionPayloadLimitExceeded;
				return false;
			}
			const size_t growth = sizeof(GpuTileExtensionRecord) + payload.size();
			if(FreeExtensions.empty() && !CheckResidentGrowth(growth, error)) {
				return false;
			}
			if(!FreeExtensions.empty() && payload.size() > oldPayloadSize &&
				!CheckResidentGrowth(payload.size() - oldPayloadSize, error)) {
				return false;
			}
			if(FreeExtensions.empty()) {
				if(!EnsureExtensionTier(Extensions.size() + 1, structural)) {
					error = GpuTileAssetRegistryError::ExtensionLimitExceeded;
					return false;
				}
				output = (uint32_t)Extensions.size();
				Extensions.emplace_back();
			} else {
				output = FreeExtensions.back();
				FreeExtensions.pop_back();
				RemoveHashIndex(ExtensionHashes, Extensions[output].Hash, output);
			}
			ExtensionBlock& block = Extensions[output];
			block.Version = version;
			block.Payload = payload;
			block.Hash = hash;
			block.RefCount = 1;
			block.Active = true;
			block.Retired = false;
			block.RetireSerial = 0;
			ExtensionHashes.emplace(hash, output);
			return true;
		}

		void ReleaseDepth(uint32_t index, uint64_t frameSerial)
		{
			if(index >= DepthBlocks.size() || !DepthBlocks[index].Active ||
				DepthBlocks[index].RefCount == 0) {
				return;
			}
			DepthBlock& block = DepthBlocks[index];
			if(--block.RefCount == 0) {
				block.Active = false;
				block.Retired = true;
				block.RetireSerial = RetireAfter(
					frameSerial,
					Limits.MaximumFramesInFlight
				);
			}
		}

		void ReleaseMaterial(uint32_t index, uint64_t frameSerial)
		{
			if(index >= MaterialBlocks.size() || !MaterialBlocks[index].Active ||
				MaterialBlocks[index].RefCount == 0) {
				return;
			}
			MaterialBlock& block = MaterialBlocks[index];
			if(--block.RefCount == 0) {
				block.Active = false;
				block.Retired = true;
				block.RetireSerial = RetireAfter(
					frameSerial,
					Limits.MaximumFramesInFlight
				);
			}
		}

		void ReleaseExtension(uint32_t index, uint64_t frameSerial)
		{
			if(index == GpuTileNoExtension || index >= Extensions.size() ||
				!Extensions[index].Active || Extensions[index].RefCount == 0) {
				return;
			}
			ExtensionBlock& block = Extensions[index];
			if(--block.RefCount == 0) {
				block.Active = false;
				block.Retired = true;
				block.RetireSerial = RetireAfter(
					frameSerial,
					Limits.MaximumFramesInFlight
				);
			}
		}

		GpuTileAssetHeader MakeHeader(
			uint32_t depthIndex,
			uint32_t materialIndex,
			uint32_t extensionIndex,
			const NormalizedAssetScalars& scalars,
			uint32_t contentRevision
		) const
		{
			GpuTileAssetHeader header;
			header.DepthBase = depthIndex * GpuTileAssetTexelCount;
			header.MaterialBase = materialIndex * GpuTileAssetTexelCount;
			header.ContentRevision = contentRevision;
			header.FlagsAndDensity = scalars.Flags |
				((scalars.Density << GpuTileAssetDensityShift) &
					GpuTileAssetDensityMask);
			header.ExtensionIndex = extensionIndex;
			header.OffsetX = scalars.OffsetX;
			header.OffsetY = scalars.OffsetY;
			header.OffsetZ = scalars.OffsetZ;
			header.Displace = scalars.Displace;
			header.Weight = scalars.Weight;
			header.DepthMultiplier = scalars.DepthMultiplier;
			header.Randomness = scalars.Randomness;
			return header;
		}

		bool CreateAsset(
			uint32_t depthIndex,
			uint32_t materialIndex,
			uint32_t extensionIndex,
			const NormalizedAssetScalars& scalars,
			uint64_t hash,
			bool defaultSlot,
			bool& structural,
			uint32_t& output,
			GpuTileAssetRegistryError& error
		)
		{
			const bool reuseRetiredSlot = !defaultSlot && !FreeAssets.empty();
			if(!reuseRetiredSlot) {
				if(Assets.size() >= Limits.MaximumAssets) {
					error = GpuTileAssetRegistryError::AssetLimitExceeded;
					return false;
				}
				if(!CheckResidentGrowth(sizeof(GpuTileAssetHeader), error)) {
					return false;
				}
				if(!EnsureAssetTier(Assets.size() + 1, structural)) {
					error = GpuTileAssetRegistryError::AssetLimitExceeded;
					return false;
				}
			}
			if(reuseRetiredSlot) {
				output = FreeAssets.back();
				FreeAssets.pop_back();
			} else {
				output = (uint32_t)Assets.size();
			}
			AssetSlot asset;
			asset.Scalars = scalars;
			asset.Hash = hash;
			asset.DepthIndex = depthIndex;
			asset.MaterialIndex = materialIndex;
			asset.ExtensionIndex = extensionIndex;
			asset.RefCount = defaultSlot ? 1 : 0;
			asset.Active = true;
			asset.Retired = false;
			asset.RetireSerial = 0;
			asset.DefaultSlot = defaultSlot;
			asset.Header = MakeHeader(
				depthIndex, materialIndex, extensionIndex, scalars,
				NextHeaderRevision()
			);
			if(reuseRetiredSlot) {
				Assets[output] = asset;
			} else {
				Assets.push_back(asset);
			}
			if(!defaultSlot) {
				AssetHashes.emplace(hash, output);
			}
			return true;
		}

		void ReleaseAsset(uint32_t index, uint64_t frameSerial)
		{
			if(index >= Assets.size() || !Assets[index].Active ||
				Assets[index].DefaultSlot || Assets[index].RefCount == 0) {
				return;
			}
			AssetSlot& asset = Assets[index];
			if(--asset.RefCount == 0) {
				asset.Active = false;
				asset.Retired = true;
				asset.RetireSerial = RetireAfter(
					frameSerial,
					Limits.MaximumFramesInFlight
				);
				RemoveHashIndex(AssetHashes, asset.Hash, index);
				ReleaseDepth(asset.DepthIndex, frameSerial);
				ReleaseMaterial(asset.MaterialIndex, frameSerial);
				ReleaseExtension(asset.ExtensionIndex, frameSerial);
			}
		}

		void FillDescription(uint32_t index, GpuTileAssetDescription& output) const
		{
			const AssetSlot& asset = Assets[index];
			output = {};
			output.Depths = DepthBlocks[asset.DepthIndex].Values;
			output.Materials = MaterialBlocks[asset.MaterialIndex].Values;
			output.Flags = asset.Scalars.Flags;
			output.Density = asset.Scalars.Density;
			output.OffsetX = asset.Scalars.OffsetX;
			output.OffsetY = asset.Scalars.OffsetY;
			output.OffsetZ = asset.Scalars.OffsetZ;
			output.Displace = asset.Scalars.Displace;
			output.Weight = asset.Scalars.Weight;
			output.DepthMultiplier = asset.Scalars.DepthMultiplier;
			output.Randomness = asset.Scalars.Randomness;
			if(asset.ExtensionIndex != GpuTileNoExtension) {
				const ExtensionBlock& extension = Extensions[asset.ExtensionIndex];
				output.ExtensionVersion = extension.Version;
				output.ExtensionPayload = extension.Payload;
			}
		}

		bool EnsureExtensionTier(size_t required, bool& structural)
		{
			if(required <= ExtensionTier) {
				return true;
			}
			const size_t tier = GrowTier(ExtensionTier, required, Limits.MaximumExtensions);
			if(tier == 0) {
				return false;
			}
			Extensions.reserve(tier);
			ExtensionTier = tier;
			structural = true;
			return true;
		}
	};
}

namespace VoxelRenderer
{
	GpuTileAssetRegistry::GpuTileAssetRegistry(GpuTileAssetRegistryLimits limits)
		: _impl(new Implementation(std::move(limits)))
	{
	}

	GpuTileAssetRegistry::~GpuTileAssetRegistry()
	{
		delete _impl;
	}

	const char* GpuTileAssetRegistryErrorName(GpuTileAssetRegistryError error)
	{
		switch(error) {
			case GpuTileAssetRegistryError::None: return "none";
			case GpuTileAssetRegistryError::NotInitialized: return "not-initialized";
			case GpuTileAssetRegistryError::InvalidLimits: return "invalid-limits";
			case GpuTileAssetRegistryError::InvalidDepth: return "invalid-depth";
			case GpuTileAssetRegistryError::InvalidScalar: return "invalid-scalar";
			case GpuTileAssetRegistryError::InvalidSourceTemplate: return "invalid-source-template";
			case GpuTileAssetRegistryError::InvalidDensity: return "invalid-density";
			case GpuTileAssetRegistryError::InvalidFlags: return "invalid-flags";
			case GpuTileAssetRegistryError::UnsupportedExtension: return "unsupported-extension";
			case GpuTileAssetRegistryError::ExtensionPayloadLimitExceeded: return "extension-payload-limit-exceeded";
			case GpuTileAssetRegistryError::AssetLimitExceeded: return "asset-limit-exceeded";
			case GpuTileAssetRegistryError::DepthBlockLimitExceeded: return "depth-block-limit-exceeded";
			case GpuTileAssetRegistryError::MaterialBlockLimitExceeded: return "material-block-limit-exceeded";
			case GpuTileAssetRegistryError::ExtensionLimitExceeded: return "extension-limit-exceeded";
			case GpuTileAssetRegistryError::SourceBindingLimitExceeded: return "source-binding-limit-exceeded";
			case GpuTileAssetRegistryError::ResidentByteBudgetExceeded: return "resident-byte-budget-exceeded";
			case GpuTileAssetRegistryError::InvalidHandle: return "invalid-handle";
			case GpuTileAssetRegistryError::SourceNotFound: return "source-not-found";
			case GpuTileAssetRegistryError::FrameSerialRegression: return "frame-serial-regression";
			case GpuTileAssetRegistryError::AllocationFailed: return "allocation-failed";
		}
		return "unknown";
	}

	bool GpuTileAssetRegistry::Initialize(
		const GpuTileAssetDescription& defaultAsset,
		GpuTileAssetRegistryError& error
	)
	{
		std::lock_guard<std::mutex> lock(_impl->Mutex);
		error = GpuTileAssetRegistryError::None;
		const GpuTileAssetRegistryLimits& limits = _impl->Limits;
		if(limits.MaximumAssets == 0 ||
			limits.MaximumAssets > GpuTileMaximumAssetSlots ||
			limits.MaximumDepthBlocks == 0 ||
			limits.MaximumMaterialBlocks == 0 ||
			limits.MaximumSourceBindings == 0 ||
			limits.MaximumFramesInFlight == 0 ||
			limits.MinimumDensity == 0 ||
			limits.MinimumDensity > limits.MaximumDensity ||
			limits.MaximumDensity > 4 || limits.MaximumDepth <= 0.0f ||
			limits.MaximumAbsoluteScalar <= 0.0f ||
			limits.MaximumRandomness < 0.0f ||
			limits.MaximumResidentPayloadBytes <
				sizeof(GpuTileAssetHeader) +
				2 * GpuTileAssetTexelCount * sizeof(uint32_t)) {
			error = GpuTileAssetRegistryError::InvalidLimits;
			_impl->Counters.RejectedOperations++;
			return false;
		}

		GpuTileAssetDescription normalized;
		NormalizedAssetScalars scalars;
		if(!_impl->ValidateDescription(defaultAsset, normalized, scalars, error)) {
			_impl->Counters.RejectedOperations++;
			return false;
		}

		try {
			const uint64_t nextGeneration = _impl->TableGeneration + 1 == 0
				? 1 : _impl->TableGeneration + 1;
			_impl->Initialized = false;
			_impl->Assets.clear();
			_impl->DepthBlocks.clear();
			_impl->MaterialBlocks.clear();
			_impl->Extensions.clear();
			_impl->FreeAssets.clear();
			_impl->FreeDepthBlocks.clear();
			_impl->FreeMaterialBlocks.clear();
			_impl->FreeExtensions.clear();
			_impl->DepthHashes.clear();
			_impl->MaterialHashes.clear();
			_impl->ExtensionHashes.clear();
			_impl->AssetHashes.clear();
			_impl->Sources.clear();
			_impl->Counters = {};
			_impl->LastMutationFrameSerial = 0;
			_impl->LastCompletedFrameSerial = 0;
			_impl->TableGeneration = nextGeneration;
			_impl->ContentRevision = 0;

			_impl->AssetTier = std::min(
				std::max<size_t>(1, limits.InitialAssetCapacity),
				limits.MaximumAssets
			);
			_impl->DepthTier = std::min(
				std::max<size_t>(1, limits.InitialBlockCapacity),
				limits.MaximumDepthBlocks
			);
			_impl->MaterialTier = std::min(
				std::max<size_t>(1, limits.InitialBlockCapacity),
				limits.MaximumMaterialBlocks
			);
			_impl->ExtensionTier = std::min(
				std::max<size_t>(1, limits.InitialBlockCapacity),
				limits.MaximumExtensions
			);
			_impl->Assets.reserve(_impl->AssetTier);
			_impl->DepthBlocks.reserve(_impl->DepthTier);
			_impl->MaterialBlocks.reserve(_impl->MaterialTier);
			_impl->Extensions.reserve(_impl->ExtensionTier);

			bool structural = false;
			uint32_t depthIndex = 0;
			uint32_t materialIndex = 0;
			uint32_t extensionIndex = GpuTileNoExtension;
			if(!_impl->AcquireDepth(
				normalized.Depths, HashDepths(normalized.Depths), structural,
				depthIndex, error
			) || !_impl->AcquireMaterial(
				normalized.Materials, HashMaterials(normalized.Materials), structural,
				materialIndex, error
			) || !_impl->AcquireExtension(
				normalized.ExtensionVersion, normalized.ExtensionPayload,
				HashExtension(normalized.ExtensionVersion, normalized.ExtensionPayload),
				structural, extensionIndex, error
			)) {
				_impl->Counters.RejectedOperations++;
				return false;
			}
			const uint64_t hash = HashAsset(
				depthIndex, materialIndex, extensionIndex, scalars
			);
			uint32_t assetIndex = GpuTileInvalidAssetIndex;
			if(!_impl->CreateAsset(
				depthIndex, materialIndex, extensionIndex, scalars, hash,
				true, structural, assetIndex, error
			) || assetIndex != 0) {
				_impl->Counters.RejectedOperations++;
				return false;
			}
			_impl->Initialized = true;
			_impl->Counters.HighWaterResidentPayloadBytes =
				_impl->ResidentPayloadBytes();
			return true;
		} catch(const std::bad_alloc&) {
			error = GpuTileAssetRegistryError::AllocationFailed;
			_impl->Counters.RejectedOperations++;
			_impl->Initialized = false;
			return false;
		}
	}

	bool GpuTileAssetRegistry::IsInitialized() const
	{
		std::lock_guard<std::mutex> lock(_impl->Mutex);
		return _impl->Initialized;
	}

	GpuTileAssetHandle GpuTileAssetRegistry::GetDefaultAssetHandle() const
	{
		std::lock_guard<std::mutex> lock(_impl->Mutex);
		return _impl->Initialized
			? GpuTileAssetHandle { 0, 0, _impl->TableGeneration }
			: GpuTileAssetHandle {};
	}

	uint64_t GpuTileAssetRegistry::GetTableGeneration() const
	{
		std::lock_guard<std::mutex> lock(_impl->Mutex);
		return _impl->Initialized ? _impl->TableGeneration : 0;
	}

	bool GpuTileAssetRegistry::UpdateDefaultAsset(
		const GpuTileAssetDescription& description,
		uint64_t frameSerial,
		GpuTileAssetHandle& output,
		GpuTileAssetRegistryError& error
	)
	{
		std::lock_guard<std::mutex> lock(_impl->Mutex);
		output = {};
		if(!_impl->Initialized) {
			error = GpuTileAssetRegistryError::NotInitialized;
			return false;
		}
		if(!_impl->ValidateFrameSerial(frameSerial, error)) {
			return false;
		}
		GpuTileAssetDescription normalized;
		NormalizedAssetScalars scalars;
		if(!_impl->ValidateDescription(description, normalized, scalars, error)) {
			_impl->Counters.RejectedOperations++;
			return false;
		}
		try {
			bool structural = false;
			uint32_t depthIndex = 0;
			uint32_t materialIndex = 0;
			uint32_t extensionIndex = GpuTileNoExtension;
			bool depthHeld = false;
			bool materialHeld = false;
			if(!_impl->AcquireDepth(
				normalized.Depths, HashDepths(normalized.Depths), structural,
				depthIndex, error
			)) {
				_impl->Counters.RejectedOperations++;
				return false;
			}
			depthHeld = true;
			if(!_impl->AcquireMaterial(
				normalized.Materials, HashMaterials(normalized.Materials), structural,
				materialIndex, error
			)) {
				_impl->ReleaseDepth(depthIndex, frameSerial);
				_impl->Counters.RejectedOperations++;
				return false;
			}
			materialHeld = true;
			if(!_impl->AcquireExtension(
				normalized.ExtensionVersion, normalized.ExtensionPayload,
				HashExtension(normalized.ExtensionVersion, normalized.ExtensionPayload),
				structural, extensionIndex, error
			)) {
				_impl->ReleaseDepth(depthIndex, frameSerial);
				_impl->ReleaseMaterial(materialIndex, frameSerial);
				_impl->Counters.RejectedOperations++;
				return false;
			}
			(void)depthHeld;
			(void)materialHeld;
			Implementation::AssetSlot& asset = _impl->Assets[0];
			if(asset.DepthIndex == depthIndex &&
				asset.MaterialIndex == materialIndex &&
				asset.ExtensionIndex == extensionIndex &&
				asset.Scalars == scalars) {
				_impl->ReleaseDepth(depthIndex, frameSerial);
				_impl->ReleaseMaterial(materialIndex, frameSerial);
				_impl->ReleaseExtension(extensionIndex, frameSerial);
				_impl->LastMutationFrameSerial = frameSerial;
				output = { 0, 0, _impl->TableGeneration };
				error = GpuTileAssetRegistryError::None;
				return true;
			}

			const uint32_t oldDepth = asset.DepthIndex;
			const uint32_t oldMaterial = asset.MaterialIndex;
			const uint32_t oldExtension = asset.ExtensionIndex;
			asset.DepthIndex = depthIndex;
			asset.MaterialIndex = materialIndex;
			asset.ExtensionIndex = extensionIndex;
			asset.Scalars = scalars;
			asset.Hash = HashAsset(depthIndex, materialIndex, extensionIndex, scalars);
			asset.Header = _impl->MakeHeader(
				depthIndex, materialIndex, extensionIndex, scalars,
				_impl->NextHeaderRevision()
			);
			_impl->ReleaseDepth(oldDepth, frameSerial);
			_impl->ReleaseMaterial(oldMaterial, frameSerial);
			_impl->ReleaseExtension(oldExtension, frameSerial);
			if(structural) {
				_impl->AdvanceTableGeneration();
			}
			for(auto& source : _impl->Sources) {
				if(source.second.UsesDefaultAsset) {
					source.second.Asset = { 0, 0, _impl->TableGeneration };
					source.second.BindingRevision = _impl->ContentRevision;
					source.second.ContentHash = HashSourceBinding(
						asset.Hash, source.second.OccurrenceTemplate, true
					);
				}
			}
			_impl->LastMutationFrameSerial = frameSerial;
			_impl->Counters.HighWaterResidentPayloadBytes = std::max(
				_impl->Counters.HighWaterResidentPayloadBytes,
				_impl->ResidentPayloadBytes()
			);
			output = { 0, 0, _impl->TableGeneration };
			error = GpuTileAssetRegistryError::None;
			return true;
		} catch(const std::bad_alloc&) {
			error = GpuTileAssetRegistryError::AllocationFailed;
			_impl->Counters.RejectedOperations++;
			return false;
		}
	}

	bool GpuTileAssetRegistry::BindSource(
		const GpuTileSourceKey& source,
		const GpuTileAssetDescription& description,
		const GpuTileSourceTemplate& occurrenceTemplate,
		uint64_t frameSerial,
		GpuTileSourceBinding& output,
		GpuTileAssetRegistryError& error
	)
	{
		std::lock_guard<std::mutex> lock(_impl->Mutex);
		output = {};
		if(!_impl->Initialized) {
			error = GpuTileAssetRegistryError::NotInitialized;
			return false;
		}
		if(!_impl->ValidateFrameSerial(frameSerial, error)) {
			return false;
		}
		auto existingSource = _impl->Sources.find(source);
		if(existingSource == _impl->Sources.end() &&
			_impl->Sources.size() >= _impl->Limits.MaximumSourceBindings) {
			error = GpuTileAssetRegistryError::SourceBindingLimitExceeded;
			_impl->Counters.RejectedOperations++;
			return false;
		}
		GpuTileAssetDescription normalized;
		NormalizedAssetScalars scalars;
		GpuTileSourceTemplate normalizedTemplate;
		if(!_impl->ValidateDescription(description, normalized, scalars, error) ||
			!_impl->NormalizeSourceTemplate(
				occurrenceTemplate, normalizedTemplate, error
			)) {
			_impl->Counters.RejectedOperations++;
			return false;
		}

		try {
			bool structural = false;
			uint32_t depthIndex = 0;
			uint32_t materialIndex = 0;
			uint32_t extensionIndex = GpuTileNoExtension;
			if(!_impl->AcquireDepth(
				normalized.Depths, HashDepths(normalized.Depths), structural,
				depthIndex, error
			)) {
				_impl->Counters.RejectedOperations++;
				return false;
			}
			if(!_impl->AcquireMaterial(
				normalized.Materials, HashMaterials(normalized.Materials), structural,
				materialIndex, error
			)) {
				_impl->ReleaseDepth(depthIndex, frameSerial);
				_impl->Counters.RejectedOperations++;
				return false;
			}
			if(!_impl->AcquireExtension(
				normalized.ExtensionVersion, normalized.ExtensionPayload,
				HashExtension(normalized.ExtensionVersion, normalized.ExtensionPayload),
				structural, extensionIndex, error
			)) {
				_impl->ReleaseDepth(depthIndex, frameSerial);
				_impl->ReleaseMaterial(materialIndex, frameSerial);
				_impl->Counters.RejectedOperations++;
				return false;
			}

			const uint64_t assetHash = HashAsset(
				depthIndex, materialIndex, extensionIndex, scalars
			);
			uint32_t targetAssetIndex = GpuTileInvalidAssetIndex;
			const bool targetExists = _impl->FindAsset(
				assetHash, depthIndex, materialIndex, extensionIndex,
				scalars, targetAssetIndex
			);
			if(targetExists) {
				_impl->Counters.AssetDeduplicationHits++;
				// The existing asset already owns one reference to each block.
				_impl->ReleaseDepth(depthIndex, frameSerial);
				_impl->ReleaseMaterial(materialIndex, frameSerial);
				_impl->ReleaseExtension(extensionIndex, frameSerial);
			} else {
				const bool canMutateCurrent =
					existingSource != _impl->Sources.end() &&
					!existingSource->second.UsesDefaultAsset &&
					existingSource->second.Asset.Index < _impl->Assets.size() &&
					_impl->Assets[existingSource->second.Asset.Index].Active &&
					_impl->Assets[existingSource->second.Asset.Index].RefCount == 1;
				if(canMutateCurrent) {
					targetAssetIndex = existingSource->second.Asset.Index;
					Implementation::AssetSlot& target =
						_impl->Assets[targetAssetIndex];
					const uint32_t oldDepth = target.DepthIndex;
					const uint32_t oldMaterial = target.MaterialIndex;
					const uint32_t oldExtension = target.ExtensionIndex;
					RemoveHashIndex(
						_impl->AssetHashes, target.Hash, targetAssetIndex
					);
					target.DepthIndex = depthIndex;
					target.MaterialIndex = materialIndex;
					target.ExtensionIndex = extensionIndex;
					target.Scalars = scalars;
					target.Hash = assetHash;
					target.Header = _impl->MakeHeader(
						depthIndex, materialIndex, extensionIndex, scalars,
						_impl->NextHeaderRevision()
					);
					_impl->AssetHashes.emplace(assetHash, targetAssetIndex);
					_impl->ReleaseDepth(oldDepth, frameSerial);
					_impl->ReleaseMaterial(oldMaterial, frameSerial);
					_impl->ReleaseExtension(oldExtension, frameSerial);
				} else {
					if(!_impl->CreateAsset(
						depthIndex, materialIndex, extensionIndex, scalars,
						assetHash, false, structural, targetAssetIndex, error
					)) {
						_impl->ReleaseDepth(depthIndex, frameSerial);
						_impl->ReleaseMaterial(materialIndex, frameSerial);
						_impl->ReleaseExtension(extensionIndex, frameSerial);
						_impl->Counters.RejectedOperations++;
						return false;
					}
					if(existingSource != _impl->Sources.end()) {
						_impl->Counters.CopyOnWriteForks++;
					}
				}
			}

			if(existingSource != _impl->Sources.end() &&
				!existingSource->second.UsesDefaultAsset &&
				existingSource->second.Asset.Index == targetAssetIndex &&
				SourceTemplateEqual(
					existingSource->second.OccurrenceTemplate,
					normalizedTemplate
				)) {
				if(structural) {
					_impl->AdvanceTableGeneration();
				}
				existingSource->second.Asset.TableGeneration =
					_impl->TableGeneration;
				output = existingSource->second;
				_impl->LastMutationFrameSerial = frameSerial;
				error = GpuTileAssetRegistryError::None;
				return true;
			}

			const bool targetAlreadyOwned =
				existingSource != _impl->Sources.end() &&
				!existingSource->second.UsesDefaultAsset &&
				existingSource->second.Asset.Index == targetAssetIndex;
			if(!targetAlreadyOwned) {
				_impl->Assets[targetAssetIndex].RefCount++;
			}
			if(structural) {
				_impl->AdvanceTableGeneration();
			}
			GpuTileSourceBinding binding;
			binding.Source = source;
			binding.Asset = {
				targetAssetIndex, 0, _impl->TableGeneration
			};
			binding.OccurrenceTemplate = normalizedTemplate;
			binding.BindingRevision = _impl->NextHeaderRevision();
			binding.ContentHash = HashSourceBinding(
				_impl->Assets[targetAssetIndex].Hash,
				normalizedTemplate,
				false
			);
			binding.UsesDefaultAsset = false;

			if(existingSource != _impl->Sources.end()) {
				const GpuTileSourceBinding old = existingSource->second;
				existingSource->second = binding;
				if(!targetAlreadyOwned) {
					if(old.UsesDefaultAsset) {
						if(_impl->Assets[0].RefCount > 1) {
							_impl->Assets[0].RefCount--;
						}
					} else {
						_impl->ReleaseAsset(old.Asset.Index, frameSerial);
					}
				}
			} else {
				_impl->Sources.emplace(source, binding);
			}
			_impl->LastMutationFrameSerial = frameSerial;
			_impl->Counters.HighWaterResidentPayloadBytes = std::max(
				_impl->Counters.HighWaterResidentPayloadBytes,
				_impl->ResidentPayloadBytes()
			);
			output = binding;
			error = GpuTileAssetRegistryError::None;
			return true;
		} catch(const std::bad_alloc&) {
			error = GpuTileAssetRegistryError::AllocationFailed;
			_impl->Counters.RejectedOperations++;
			return false;
		}
	}

	bool GpuTileAssetRegistry::BindSourceToDefault(
		const GpuTileSourceKey& source,
		const GpuTileSourceTemplate& occurrenceTemplate,
		uint64_t frameSerial,
		GpuTileSourceBinding& output,
		GpuTileAssetRegistryError& error
	)
	{
		std::lock_guard<std::mutex> lock(_impl->Mutex);
		output = {};
		if(!_impl->Initialized) {
			error = GpuTileAssetRegistryError::NotInitialized;
			return false;
		}
		if(!_impl->ValidateFrameSerial(frameSerial, error)) {
			return false;
		}
		auto existing = _impl->Sources.find(source);
		if(existing == _impl->Sources.end() &&
			_impl->Sources.size() >= _impl->Limits.MaximumSourceBindings) {
			error = GpuTileAssetRegistryError::SourceBindingLimitExceeded;
			_impl->Counters.RejectedOperations++;
			return false;
		}
		GpuTileSourceTemplate normalizedTemplate;
		if(!_impl->NormalizeSourceTemplate(
			occurrenceTemplate, normalizedTemplate, error
		)) {
			_impl->Counters.RejectedOperations++;
			return false;
		}
		if(existing != _impl->Sources.end() && existing->second.UsesDefaultAsset &&
			SourceTemplateEqual(
				existing->second.OccurrenceTemplate, normalizedTemplate
			)) {
			output = existing->second;
			_impl->LastMutationFrameSerial = frameSerial;
			error = GpuTileAssetRegistryError::None;
			return true;
		}
		try {
			GpuTileSourceBinding binding;
			binding.Source = source;
			binding.Asset = { 0, 0, _impl->TableGeneration };
			binding.OccurrenceTemplate = normalizedTemplate;
			binding.BindingRevision = _impl->NextHeaderRevision();
			binding.ContentHash = HashSourceBinding(
				_impl->Assets[0].Hash, normalizedTemplate, true
			);
			binding.UsesDefaultAsset = true;
			if(existing == _impl->Sources.end()) {
				_impl->Assets[0].RefCount++;
				_impl->Sources.emplace(source, binding);
			} else {
				const GpuTileSourceBinding old = existing->second;
				if(!old.UsesDefaultAsset) {
					_impl->Assets[0].RefCount++;
				}
				existing->second = binding;
				if(!old.UsesDefaultAsset) {
					_impl->ReleaseAsset(old.Asset.Index, frameSerial);
				}
			}
			_impl->LastMutationFrameSerial = frameSerial;
			output = binding;
			error = GpuTileAssetRegistryError::None;
			return true;
		} catch(const std::bad_alloc&) {
			error = GpuTileAssetRegistryError::AllocationFailed;
			_impl->Counters.RejectedOperations++;
			return false;
		}
	}

	bool GpuTileAssetRegistry::RemoveSource(
		const GpuTileSourceKey& source,
		uint64_t frameSerial,
		GpuTileAssetRegistryError& error
	)
	{
		std::lock_guard<std::mutex> lock(_impl->Mutex);
		if(!_impl->Initialized) {
			error = GpuTileAssetRegistryError::NotInitialized;
			return false;
		}
		if(!_impl->ValidateFrameSerial(frameSerial, error)) {
			return false;
		}
		auto existing = _impl->Sources.find(source);
		if(existing == _impl->Sources.end()) {
			error = GpuTileAssetRegistryError::SourceNotFound;
			_impl->Counters.RejectedOperations++;
			return false;
		}
		const GpuTileSourceBinding old = existing->second;
		_impl->Sources.erase(existing);
		if(old.UsesDefaultAsset) {
			if(_impl->Assets[0].RefCount > 1) {
				_impl->Assets[0].RefCount--;
			}
		} else {
			_impl->ReleaseAsset(old.Asset.Index, frameSerial);
		}
		_impl->NextHeaderRevision();
		_impl->LastMutationFrameSerial = frameSerial;
		error = GpuTileAssetRegistryError::None;
		return true;
	}

	bool GpuTileAssetRegistry::TryGetSourceBinding(
		const GpuTileSourceKey& source,
		GpuTileSourceBinding& output
	) const
	{
		std::lock_guard<std::mutex> lock(_impl->Mutex);
		output = {};
		if(!_impl->Initialized) {
			return false;
		}
		auto match = _impl->Sources.find(source);
		if(match == _impl->Sources.end()) {
			return false;
		}
		output = match->second;
		return true;
	}

	bool GpuTileAssetRegistry::TryGetAssetDescription(
		const GpuTileAssetHandle& handle,
		GpuTileAssetDescription& output,
		GpuTileAssetRegistryError& error
	) const
	{
		std::lock_guard<std::mutex> lock(_impl->Mutex);
		output = {};
		if(!_impl->Initialized) {
			error = GpuTileAssetRegistryError::NotInitialized;
			return false;
		}
		if(handle.TableGeneration != _impl->TableGeneration ||
			handle.Index >= _impl->Assets.size() ||
			!_impl->Assets[handle.Index].Active) {
			error = GpuTileAssetRegistryError::InvalidHandle;
			return false;
		}
		try {
			_impl->FillDescription(handle.Index, output);
			error = GpuTileAssetRegistryError::None;
			return true;
		} catch(const std::bad_alloc&) {
			error = GpuTileAssetRegistryError::AllocationFailed;
			return false;
		}
	}

	bool GpuTileAssetRegistry::TryGetAssetHeader(
		const GpuTileAssetHandle& handle,
		GpuTileAssetHeader& output,
		GpuTileAssetRegistryError& error
	) const
	{
		std::lock_guard<std::mutex> lock(_impl->Mutex);
		output = {};
		if(!_impl->Initialized) {
			error = GpuTileAssetRegistryError::NotInitialized;
			return false;
		}
		if(handle.TableGeneration != _impl->TableGeneration ||
			handle.Index >= _impl->Assets.size() ||
			!_impl->Assets[handle.Index].Active) {
			error = GpuTileAssetRegistryError::InvalidHandle;
			return false;
		}
		output = _impl->Assets[handle.Index].Header;
		error = GpuTileAssetRegistryError::None;
		return true;
	}

	bool GpuTileAssetRegistry::CollectRetired(
		uint64_t completedFrameSerial,
		GpuTileAssetRegistryError& error
	)
	{
		std::lock_guard<std::mutex> lock(_impl->Mutex);
		if(!_impl->Initialized) {
			error = GpuTileAssetRegistryError::NotInitialized;
			return false;
		}
		if(completedFrameSerial < _impl->LastCompletedFrameSerial) {
			error = GpuTileAssetRegistryError::FrameSerialRegression;
			_impl->Counters.RejectedOperations++;
			return false;
		}
		for(uint32_t index = 1; index < _impl->Assets.size(); index++) {
			Implementation::AssetSlot& asset = _impl->Assets[index];
			if(asset.Retired && asset.RetireSerial <= completedFrameSerial) {
				asset.Retired = false;
				asset.RetireSerial = 0;
				_impl->FreeAssets.push_back(index);
			}
		}
		for(uint32_t index = 0; index < _impl->DepthBlocks.size(); index++) {
			Implementation::DepthBlock& block = _impl->DepthBlocks[index];
			if(block.Retired && block.RetireSerial <= completedFrameSerial) {
				RemoveHashIndex(_impl->DepthHashes, block.Hash, index);
				block.Retired = false;
				block.RetireSerial = 0;
				_impl->FreeDepthBlocks.push_back(index);
			}
		}
		for(uint32_t index = 0; index < _impl->MaterialBlocks.size(); index++) {
			Implementation::MaterialBlock& block = _impl->MaterialBlocks[index];
			if(block.Retired && block.RetireSerial <= completedFrameSerial) {
				RemoveHashIndex(_impl->MaterialHashes, block.Hash, index);
				block.Retired = false;
				block.RetireSerial = 0;
				_impl->FreeMaterialBlocks.push_back(index);
			}
		}
		for(uint32_t index = 0; index < _impl->Extensions.size(); index++) {
			Implementation::ExtensionBlock& block = _impl->Extensions[index];
			if(block.Retired && block.RetireSerial <= completedFrameSerial) {
				RemoveHashIndex(_impl->ExtensionHashes, block.Hash, index);
				block.Retired = false;
				block.RetireSerial = 0;
				block.Payload.clear();
				_impl->FreeExtensions.push_back(index);
			}
		}
		_impl->LastCompletedFrameSerial = completedFrameSerial;
		error = GpuTileAssetRegistryError::None;
		return true;
	}

	bool GpuTileAssetRegistry::BuildSnapshot(
		GpuTileAssetRegistrySnapshot& output,
		GpuTileAssetRegistryError& error
	) const
	{
		std::lock_guard<std::mutex> lock(_impl->Mutex);
		output = {};
		if(!_impl->Initialized) {
			error = GpuTileAssetRegistryError::NotInitialized;
			return false;
		}
		try {
			output.TableGeneration = _impl->TableGeneration;
			output.RegistryContentRevision = _impl->ContentRevision;
			output.DefaultAssetIndex = 0;
			output.LayoutVersion = GpuTileAssetLayoutVersion;
			output.Headers.reserve(_impl->Assets.size());
			output.ActiveAssetSlots.reserve(_impl->Assets.size());
			for(const Implementation::AssetSlot& asset : _impl->Assets) {
				output.Headers.push_back(asset.Header);
				output.ActiveAssetSlots.push_back(asset.Active ? 1 : 0);
			}
			output.Depths.resize(
				_impl->DepthBlocks.size() * GpuTileAssetTexelCount
			);
			for(size_t index = 0; index < _impl->DepthBlocks.size(); index++) {
				std::copy(
					_impl->DepthBlocks[index].Values.begin(),
					_impl->DepthBlocks[index].Values.end(),
					output.Depths.begin() + index * GpuTileAssetTexelCount
				);
			}
			output.Materials.resize(
				_impl->MaterialBlocks.size() * GpuTileAssetTexelCount
			);
			for(size_t index = 0; index < _impl->MaterialBlocks.size(); index++) {
				std::copy(
					_impl->MaterialBlocks[index].Values.begin(),
					_impl->MaterialBlocks[index].Values.end(),
					output.Materials.begin() + index * GpuTileAssetTexelCount
				);
			}
			output.Extensions.resize(_impl->Extensions.size());
			for(size_t index = 0; index < _impl->Extensions.size(); index++) {
				const Implementation::ExtensionBlock& extension =
					_impl->Extensions[index];
				if(!extension.Active) {
					continue;
				}
				if(output.ExtensionPayload.size() >
					std::numeric_limits<uint32_t>::max() ||
					extension.Payload.size() >
					std::numeric_limits<uint32_t>::max() -
						output.ExtensionPayload.size()) {
					error = GpuTileAssetRegistryError::ExtensionPayloadLimitExceeded;
					output = {};
					return false;
				}
				GpuTileExtensionRecord& record = output.Extensions[index];
				record.Version = extension.Version;
				record.PayloadOffset = (uint32_t)output.ExtensionPayload.size();
				record.PayloadSize = (uint32_t)extension.Payload.size();
				output.ExtensionPayload.insert(
					output.ExtensionPayload.end(),
					extension.Payload.begin(),
					extension.Payload.end()
				);
			}
			output.SourceBindings.reserve(_impl->Sources.size());
			for(const auto& source : _impl->Sources) {
				output.SourceBindings.push_back(source.second);
			}
			std::sort(
				output.SourceBindings.begin(),
				output.SourceBindings.end(),
				[](const GpuTileSourceBinding& left,
					const GpuTileSourceBinding& right) {
					return left.Source < right.Source;
				}
			);
			error = GpuTileAssetRegistryError::None;
			return true;
		} catch(const std::bad_alloc&) {
			output = {};
			error = GpuTileAssetRegistryError::AllocationFailed;
			return false;
		}
	}

	GpuTileAssetRegistryStats GpuTileAssetRegistry::GetStats() const
	{
		std::lock_guard<std::mutex> lock(_impl->Mutex);
		GpuTileAssetRegistryStats result = _impl->Counters;
		result.TableGeneration = _impl->Initialized ? _impl->TableGeneration : 0;
		result.RegistryContentRevision = _impl->ContentRevision;
		result.SourceBindingCount = _impl->Sources.size();
		result.AssetSlotCount = _impl->Assets.size();
		result.DepthBlockSlotCount = _impl->DepthBlocks.size();
		result.MaterialBlockSlotCount = _impl->MaterialBlocks.size();
		result.ExtensionSlotCount = _impl->Extensions.size();
		for(const auto& source : _impl->Sources) {
			if(source.second.UsesDefaultAsset) {
				result.DefaultSourceBindingCount++;
			}
		}
		for(const Implementation::AssetSlot& asset : _impl->Assets) {
			if(asset.Active) {
				result.ActiveAssetCount++;
				result.ActivePayloadBytes += sizeof(GpuTileAssetHeader);
			} else {
				result.InactiveTableBytes += sizeof(GpuTileAssetHeader);
				if(asset.Retired) {
					result.RetiredAssetCount++;
					result.RetiredPayloadBytes +=
						sizeof(GpuTileAssetHeader);
				}
			}
		}
		result.FreeAssetCount = _impl->FreeAssets.size();
		for(const Implementation::DepthBlock& block : _impl->DepthBlocks) {
			if(block.Active) {
				result.ActiveDepthBlockCount++;
				result.ActivePayloadBytes +=
					GpuTileAssetTexelCount * sizeof(float);
			} else if(block.Retired) {
				result.RetiredDepthBlockCount++;
				result.RetiredPayloadBytes +=
					GpuTileAssetTexelCount * sizeof(float);
			}
		}
		for(const Implementation::MaterialBlock& block : _impl->MaterialBlocks) {
			if(block.Active) {
				result.ActiveMaterialBlockCount++;
				result.ActivePayloadBytes +=
					GpuTileAssetTexelCount * sizeof(uint32_t);
			} else if(block.Retired) {
				result.RetiredMaterialBlockCount++;
				result.RetiredPayloadBytes +=
					GpuTileAssetTexelCount * sizeof(uint32_t);
			}
		}
		for(const Implementation::ExtensionBlock& extension : _impl->Extensions) {
			const size_t bytes = sizeof(GpuTileExtensionRecord) +
				extension.Payload.size();
			if(extension.Active) {
				result.ActiveExtensionCount++;
				result.ActivePayloadBytes += bytes;
			} else if(extension.Retired) {
				result.RetiredExtensionCount++;
				result.RetiredPayloadBytes += bytes;
			}
		}
		result.FreeDepthBlockCount = _impl->FreeDepthBlocks.size();
		result.FreeMaterialBlockCount = _impl->FreeMaterialBlocks.size();
		result.FreeExtensionCount = _impl->FreeExtensions.size();
		result.ResidentPayloadBytes = _impl->ResidentPayloadBytes();
		result.CapacityPayloadBytes =
			_impl->Assets.capacity() * sizeof(GpuTileAssetHeader) +
			_impl->DepthBlocks.capacity() * GpuTileAssetTexelCount * sizeof(float) +
			_impl->MaterialBlocks.capacity() * GpuTileAssetTexelCount * sizeof(uint32_t) +
			_impl->Extensions.capacity() * sizeof(GpuTileExtensionRecord);
		for(const Implementation::ExtensionBlock& extension : _impl->Extensions) {
			result.CapacityPayloadBytes += extension.Payload.capacity();
		}
		return result;
	}

	const GpuTileAssetRegistryLimits& GpuTileAssetRegistry::GetLimits() const
	{
		return _impl->Limits;
	}
}
