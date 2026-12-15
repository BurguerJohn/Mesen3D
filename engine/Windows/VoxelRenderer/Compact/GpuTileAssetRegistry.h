#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <type_traits>
#include <vector>

namespace VoxelRenderer
{
	constexpr uint32_t GpuTileAssetLayoutVersion = 1;
	constexpr uint32_t GpuTileAssetTexelCount = 64;
	constexpr uint32_t GpuTileNoExtension = 0xFFFFFFFFU;
	constexpr uint32_t GpuTileInvalidAssetIndex = 0xFFFFFFFFU;
	constexpr uint32_t GpuTileMaximumAssetSlots = 4096;
	constexpr uint64_t GpuTileSourceDomainBackground = 1;
	constexpr uint64_t GpuTileSourceDomainObjectPageBase = 0x100;
	constexpr uint32_t GpuTileMaximumObjectPagesPerAxis = 8;

	constexpr uint64_t GpuTileObjectPageDomain(
		uint32_t pageX,
		uint32_t pageY
	)
	{
		return GpuTileSourceDomainObjectPageBase +
			pageY * GpuTileMaximumObjectPagesPerAxis + pageX;
	}

	// Density is packed separately so flags can grow without changing the
	// 80-byte heightmap-cell shader ABI. Unknown flag bits are rejected by the registry.
	constexpr uint32_t GpuTileAssetDensityShift = 16;
	constexpr uint32_t GpuTileAssetDensityMask =
		0x0FU << GpuTileAssetDensityShift;

	enum GpuTileAssetFlags : uint32_t
	{
		GpuTileAssetHasPivot = 1U << 0,
		GpuTileAssetSoftEdges = 1U << 1,
		GpuTileAssetCompleteObjRule = 1U << 2,
		GpuTileAssetModelBacked = 1U << 3,
		GpuTileAssetAuthoredDepth = 1U << 4,
		GpuTileAssetAuthoredMaterial = 1U << 5,
		GpuTileAssetRandomnessV1 = 1U << 6
	};

	constexpr uint32_t GpuTileAssetKnownFlags =
		GpuTileAssetHasPivot |
		GpuTileAssetSoftEdges |
		GpuTileAssetCompleteObjRule |
		GpuTileAssetModelBacked |
		GpuTileAssetAuthoredDepth |
		GpuTileAssetAuthoredMaterial |
		GpuTileAssetRandomnessV1;

	struct alignas(16) GpuTileAssetHeader
	{
		uint32_t DepthBase = 0;
		uint32_t MaterialBase = 0;
		uint32_t ContentRevision = 0;
		uint32_t FlagsAndDensity = 0;

		uint32_t ExtensionIndex = GpuTileNoExtension;
		uint32_t Reserved0 = 0;
		float OffsetX = 0.0f;
		float OffsetY = 0.0f;

		float OffsetZ = 0.0f;
		float Displace = 0.0f;
		float Weight = 0.0f;
		float DepthMultiplier = 1.0f;

		float Randomness = 0.0f;
		float Reserved1 = 0.0f;
		uint32_t Reserved2 = 0;
		uint32_t Reserved3 = 0;
	};

	static_assert(
		std::is_standard_layout<GpuTileAssetHeader>::value,
		"The tile asset header must remain a standard-layout GPU contract"
	);
	static_assert(
		sizeof(GpuTileAssetHeader) == 64,
		"The compact tile asset header must remain exactly 64 bytes"
	);
	static_assert(alignof(GpuTileAssetHeader) == 16, "GPU header alignment changed");
	static_assert(offsetof(GpuTileAssetHeader, DepthBase) == 0, "GPU ABI changed");
	static_assert(offsetof(GpuTileAssetHeader, ExtensionIndex) == 16, "GPU ABI changed");
	static_assert(offsetof(GpuTileAssetHeader, OffsetZ) == 32, "GPU ABI changed");
	static_assert(offsetof(GpuTileAssetHeader, Randomness) == 48, "GPU ABI changed");

	struct GpuTileAssetHandle
	{
		uint32_t Index = GpuTileInvalidAssetIndex;
		uint32_t Reserved = 0;
		uint64_t TableGeneration = 0;

		constexpr bool IsValid() const
		{
			return Index != GpuTileInvalidAssetIndex && TableGeneration != 0;
		}

		constexpr bool operator==(const GpuTileAssetHandle& right) const
		{
			return Index == right.Index &&
				TableGeneration == right.TableGeneration;
		}

		constexpr bool operator!=(const GpuTileAssetHandle& right) const
		{
			return !(*this == right);
		}
	};

	static_assert(sizeof(GpuTileAssetHandle) == 16, "Asset handle ABI changed");

	struct GpuTileSourceKey
	{
		// Domain prevents an OBJ signature, a BG tile signature and a profile
		// rule id with the same numeric value from aliasing accidentally.
		uint64_t Domain = 0;
		uint64_t Signature = 0;

		constexpr bool operator==(const GpuTileSourceKey& right) const
		{
			return Domain == right.Domain && Signature == right.Signature;
		}

		constexpr bool operator<(const GpuTileSourceKey& right) const
		{
			return Domain < right.Domain ||
				(Domain == right.Domain && Signature < right.Signature);
		}
	};

	struct GpuTileSourceTemplate
	{
		float PivotX = 0.0f;
		float PivotY = 0.0f;
		float PivotRotation = 0.0f;
		uint32_t RandomSeed = 0;
		uint64_t ModelAssetId = 0;
		uint32_t Flags = 0;
		uint32_t Reserved = 0;
	};

	struct GpuTileSourceBinding
	{
		GpuTileSourceKey Source = {};
		GpuTileAssetHandle Asset = {};
		GpuTileSourceTemplate OccurrenceTemplate = {};
		uint64_t BindingRevision = 0;
		uint64_t ContentHash = 0;
		bool UsesDefaultAsset = false;
	};

	struct GpuTileAssetDescription
	{
		std::array<float, GpuTileAssetTexelCount> Depths = {};
		std::array<uint32_t, GpuTileAssetTexelCount> Materials = {};
		uint32_t Flags = 0;
		uint32_t Density = 1;
		float OffsetX = 0.0f;
		float OffsetY = 0.0f;
		float OffsetZ = 0.0f;
		float Displace = 0.0f;
		float Weight = 0.0f;
		float DepthMultiplier = 1.0f;
		float Randomness = 0.0f;
		uint32_t ExtensionVersion = 0;
		std::vector<uint8_t> ExtensionPayload;

		GpuTileAssetDescription()
		{
			Depths.fill(1.0f);
		}
	};

	struct GpuTileAssetRegistryLimits
	{
		size_t MaximumAssets = 4096;
		size_t MaximumDepthBlocks = 4096;
		size_t MaximumMaterialBlocks = 4096;
		size_t MaximumExtensions = 1024;
		size_t MaximumSourceBindings = 65536;
		size_t MaximumExtensionPayloadBytes = 4U * 1024U * 1024U;
		size_t MaximumResidentPayloadBytes = 16U * 1024U * 1024U;
		uint32_t MaximumFramesInFlight = 3;
		uint32_t MinimumDensity = 1;
		uint32_t MaximumDensity = 4;
		float MaximumDepth = 100000.0f;
		float MaximumAbsoluteScalar = 100000.0f;
		float MaximumRandomness = 100000.0f;
		size_t InitialAssetCapacity = 256;
		size_t InitialBlockCapacity = 256;
		// Optional extensions are rejected unless their exact version appears
		// here. An empty list deliberately enables only the base ABI.
		std::vector<uint32_t> SupportedExtensionVersions;
	};

	enum class GpuTileAssetRegistryError : uint8_t
	{
		None,
		NotInitialized,
		InvalidLimits,
		InvalidDepth,
		InvalidScalar,
		InvalidSourceTemplate,
		InvalidDensity,
		InvalidFlags,
		UnsupportedExtension,
		ExtensionPayloadLimitExceeded,
		AssetLimitExceeded,
		DepthBlockLimitExceeded,
		MaterialBlockLimitExceeded,
		ExtensionLimitExceeded,
		SourceBindingLimitExceeded,
		ResidentByteBudgetExceeded,
		InvalidHandle,
		SourceNotFound,
		FrameSerialRegression,
		AllocationFailed
	};

	struct GpuTileAssetRegistryStats
	{
		uint64_t TableGeneration = 0;
		uint64_t RegistryContentRevision = 0;
		size_t SourceBindingCount = 0;
		size_t DefaultSourceBindingCount = 0;
		size_t AssetSlotCount = 0;
		size_t ActiveAssetCount = 0;
		size_t RetiredAssetCount = 0;
		size_t FreeAssetCount = 0;
		size_t DepthBlockSlotCount = 0;
		size_t ActiveDepthBlockCount = 0;
		size_t MaterialBlockSlotCount = 0;
		size_t ActiveMaterialBlockCount = 0;
		size_t ExtensionSlotCount = 0;
		size_t ActiveExtensionCount = 0;
		size_t RetiredDepthBlockCount = 0;
		size_t RetiredMaterialBlockCount = 0;
		size_t RetiredExtensionCount = 0;
		size_t FreeDepthBlockCount = 0;
		size_t FreeMaterialBlockCount = 0;
		size_t FreeExtensionCount = 0;
		size_t ActivePayloadBytes = 0;
		size_t ResidentPayloadBytes = 0;
		size_t CapacityPayloadBytes = 0;
		size_t RetiredPayloadBytes = 0;
		size_t InactiveTableBytes = 0;
		size_t HighWaterResidentPayloadBytes = 0;
		uint64_t DepthDeduplicationHits = 0;
		uint64_t MaterialDeduplicationHits = 0;
		uint64_t AssetDeduplicationHits = 0;
		uint64_t ExtensionDeduplicationHits = 0;
		uint64_t HashCandidatesCompared = 0;
		uint64_t HashCollisionsDetected = 0;
		uint64_t CopyOnWriteForks = 0;
		uint64_t RejectedOperations = 0;
	};

	struct GpuTileExtensionRecord
	{
		uint32_t Version = 0;
		uint32_t PayloadOffset = 0;
		uint32_t PayloadSize = 0;
		uint32_t Reserved = 0;
	};

	struct GpuTileAssetRegistrySnapshot
	{
		uint64_t TableGeneration = 0;
		uint64_t RegistryContentRevision = 0;
		uint32_t DefaultAssetIndex = 0;
		uint32_t LayoutVersion = GpuTileAssetLayoutVersion;
		std::vector<GpuTileAssetHeader> Headers;
		std::vector<uint8_t> ActiveAssetSlots;
		std::vector<float> Depths;
		std::vector<uint32_t> Materials;
		std::vector<GpuTileExtensionRecord> Extensions;
		std::vector<uint8_t> ExtensionPayload;
		std::vector<GpuTileSourceBinding> SourceBindings;
	};

	class GpuTileAssetRegistry
	{
	private:
		struct Implementation;
		Implementation* _impl = nullptr;

	public:
		explicit GpuTileAssetRegistry(
			GpuTileAssetRegistryLimits limits = {}
		);
		~GpuTileAssetRegistry();

		GpuTileAssetRegistry(const GpuTileAssetRegistry&) = delete;
		GpuTileAssetRegistry& operator=(const GpuTileAssetRegistry&) = delete;

		bool Initialize(
			const GpuTileAssetDescription& defaultAsset,
			GpuTileAssetRegistryError& error
		);
		bool IsInitialized() const;

		GpuTileAssetHandle GetDefaultAssetHandle() const;
		uint64_t GetTableGeneration() const;

		bool UpdateDefaultAsset(
			const GpuTileAssetDescription& description,
			uint64_t frameSerial,
			GpuTileAssetHandle& output,
			GpuTileAssetRegistryError& error
		);

		bool BindSource(
			const GpuTileSourceKey& source,
			const GpuTileAssetDescription& description,
			const GpuTileSourceTemplate& occurrenceTemplate,
			uint64_t frameSerial,
			GpuTileSourceBinding& output,
			GpuTileAssetRegistryError& error
		);

		bool BindSourceToDefault(
			const GpuTileSourceKey& source,
			const GpuTileSourceTemplate& occurrenceTemplate,
			uint64_t frameSerial,
			GpuTileSourceBinding& output,
			GpuTileAssetRegistryError& error
		);

		bool RemoveSource(
			const GpuTileSourceKey& source,
			uint64_t frameSerial,
			GpuTileAssetRegistryError& error
		);

		bool TryGetSourceBinding(
			const GpuTileSourceKey& source,
			GpuTileSourceBinding& output
		) const;

		bool TryGetAssetDescription(
			const GpuTileAssetHandle& handle,
			GpuTileAssetDescription& output,
			GpuTileAssetRegistryError& error
		) const;

		bool TryGetAssetHeader(
			const GpuTileAssetHandle& handle,
			GpuTileAssetHeader& output,
			GpuTileAssetRegistryError& error
		) const;

		// Retired ranges remain byte-for-byte intact until completedFrameSerial
		// passes their maximum in-flight window. This function never calls GPU
		// APIs and only makes safe CPU slots eligible for later reuse.
		bool CollectRetired(
			uint64_t completedFrameSerial,
			GpuTileAssetRegistryError& error
		);

		bool BuildSnapshot(
			GpuTileAssetRegistrySnapshot& output,
			GpuTileAssetRegistryError& error
		) const;

		GpuTileAssetRegistryStats GetStats() const;
		const GpuTileAssetRegistryLimits& GetLimits() const;
	};

	const char* GpuTileAssetRegistryErrorName(
		GpuTileAssetRegistryError error
	);
}
