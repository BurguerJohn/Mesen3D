#include "Common.h"
#include "VoxelProfileSettingsInternal.h"

#include <algorithm>

namespace VoxelRenderer::ProfileInternal
{
	// GpuTileAssetRegistry owns revisions only for the lifetime of one registry
	// instance. Complete profile publication intentionally builds a replacement
	// registry off to the side, so two profiles with the same topology can end up
	// with identical local generations even when every depth value changed. The
	// renderer treats TableGeneration as the GPU-buffer identity; namespace that
	// local generation here so a replacement registry can never alias the buffers
	// uploaded for its predecessor.
	static GpuTileAssetRegistry* PublishedGpuTileRegistry = nullptr;
	static uint64_t PublishedGpuTileLocalGeneration = 0;
	static uint64_t PublishedGpuTileTableGeneration = 0;

	VoxelRenderer::GpuTileAssetDescription BuildGpuTileDescriptionLocked(
		uint64_t signature,
		VoxelRenderer::GpuTileSourceTemplate& occurrenceTemplate
	)
	{
		using namespace VoxelRenderer;
		const ProfileTileDefaults& defaults = ProfileStorage->TileDefaults;
		GpuTileAssetDescription description;
		description.Depths.fill(defaults.Depth);
		description.Materials.fill(defaults.PackedMaterial);
		description.OffsetX = defaults.OffsetX;
		description.OffsetY = defaults.OffsetY;
		description.OffsetZ = defaults.OffsetZ;
		ProfileTileTransform transform = defaults.Transform;

		auto bump = BgTileBumpMaps.find(signature);
		if(bump != BgTileBumpMaps.end() && bump->second != nullptr &&
			bump->second->Depths.size() == GpuTileAssetTexelCount) {
			std::copy(
				bump->second->Depths.begin(),
				bump->second->Depths.end(),
				description.Depths.begin()
			);
			description.Flags |= GpuTileAssetAuthoredDepth;
		}
		auto material = BgTileMaterialMaps.find(signature);
		if(material != BgTileMaterialMaps.end() && material->second != nullptr &&
			material->second->PackedValues.size() == GpuTileAssetTexelCount) {
			std::copy(
				material->second->PackedValues.begin(),
				material->second->PackedValues.end(),
				description.Materials.begin()
			);
			description.Flags |= GpuTileAssetAuthoredMaterial;
		}
		auto authoredTransform = BgTileTransforms.find(signature);
		if(authoredTransform != BgTileTransforms.end() &&
			authoredTransform->second != nullptr) {
			transform = *authoredTransform->second;
		}
		description.Displace = transform.Displace;
		description.Weight = transform.Weight;
		description.DepthMultiplier = transform.DepthMultiplier;
		description.Density = transform.Density;
		description.Randomness = transform.Randomness;
		if(transform.HasPivot) {
			description.Flags |= GpuTileAssetHasPivot;
		}
		if(transform.SoftEdges) {
			description.Flags |= GpuTileAssetSoftEdges;
		}
		if(transform.Randomness != 0.0f) {
			description.Flags |= GpuTileAssetRandomnessV1;
		}

		occurrenceTemplate = {};
		occurrenceTemplate.PivotX = transform.PivotX;
		occurrenceTemplate.PivotY = transform.PivotY;
		occurrenceTemplate.PivotRotation = transform.Rotation;
		occurrenceTemplate.RandomSeed =
			(uint32_t)(signature ^ (signature >> 32));
		occurrenceTemplate.Flags = description.Flags;
		auto model = BgTileModels.find(signature);
		if(model != BgTileModels.end() && model->second != nullptr) {
			description.Flags |= GpuTileAssetModelBacked;
			occurrenceTemplate.Flags |= GpuTileAssetModelBacked;
			occurrenceTemplate.ModelAssetId = model->second->AssetId;
		}
		return description;
	}

	VoxelRenderer::GpuTileAssetDescription BuildGpuTileDefaultLocked()
	{
		VoxelRenderer::GpuTileSourceTemplate ignored;
		return BuildGpuTileDescriptionLocked(0, ignored);
	}

	bool BuildGpuObjPageDescriptionLocked(
		uint64_t signature,
		uint32_t pageX,
		uint32_t pageY,
		VoxelRenderer::GpuTileAssetDescription& output
	)
	{
		using namespace VoxelRenderer;
		output = BuildGpuTileDefaultLocked();
		output.Flags |= GpuTileAssetCompleteObjRule;
		const auto bump = ObjBumpMaps.find(signature);
		const auto material = ObjMaterialMaps.find(signature);
		const bool hasDepth = bump != ObjBumpMaps.end() &&
			bump->second != nullptr && pageX * 8 < bump->second->Width &&
			pageY * 8 < bump->second->Height;
		const bool hasMaterial = material != ObjMaterialMaps.end() &&
			material->second != nullptr && pageX * 8 < material->second->Width &&
			pageY * 8 < material->second->Height;
		if(!hasDepth && !hasMaterial) return false;
		if(hasDepth) output.Flags |= GpuTileAssetAuthoredDepth;
		if(hasMaterial) output.Flags |= GpuTileAssetAuthoredMaterial;
		for(uint32_t localY = 0; localY < 8; localY++) {
			for(uint32_t localX = 0; localX < 8; localX++) {
				const uint32_t sourceX = pageX * 8 + localX;
				const uint32_t sourceY = pageY * 8 + localY;
				const size_t target = (size_t)localY * 8 + localX;
				if(hasDepth && sourceX < bump->second->Width &&
					sourceY < bump->second->Height) {
					output.Depths[target] = bump->second->Depths[
						(size_t)sourceY * bump->second->Width + sourceX
					];
				}
				if(hasMaterial && sourceX < material->second->Width &&
					sourceY < material->second->Height) {
					output.Materials[target] = material->second->PackedValues[
						(size_t)sourceY * material->second->Width + sourceX
					];
				}
			}
		}
		return true;
	}

	bool HasGpuTileSourceLocked(uint64_t signature)
	{
		return BgTileBumpMaps.find(signature) != BgTileBumpMaps.end() ||
			BgTileMaterialMaps.find(signature) != BgTileMaterialMaps.end() ||
			BgTileTransforms.find(signature) != BgTileTransforms.end() ||
			BgTileModels.find(signature) != BgTileModels.end();
	}

	bool PublishGpuTileSnapshotLocked(
		VoxelRenderer::GpuTileAssetRegistry& registry
	)
	{
		using namespace VoxelRenderer;
		auto snapshot = std::make_shared<GpuTileAssetRegistrySnapshot>();
		GpuTileAssetRegistryError error = GpuTileAssetRegistryError::None;
		if(!registry.BuildSnapshot(*snapshot, error)) {
			return false;
		}
		const uint64_t localGeneration = snapshot->TableGeneration;
		if(PublishedGpuTileRegistry != &registry ||
			PublishedGpuTileLocalGeneration != localGeneration) {
			PublishedGpuTileTableGeneration++;
			if(PublishedGpuTileTableGeneration == 0) {
				PublishedGpuTileTableGeneration = 1;
			}
			PublishedGpuTileRegistry = &registry;
			PublishedGpuTileLocalGeneration = localGeneration;
		}
		snapshot->TableGeneration = PublishedGpuTileTableGeneration;
		for(GpuTileSourceBinding& binding : snapshot->SourceBindings) {
			binding.Asset.TableGeneration =
				PublishedGpuTileTableGeneration;
		}
		GpuTileRegistrySnapshot = std::move(snapshot);
		return true;
	}

	void InvalidateGpuTileRegistryLocked()
	{
		// A compact snapshot is optional while the rollout is in shadow/fallback
		// mode, but it must never describe an older profile transaction. Dropping
		// both objects makes the next reader rebuild from the current immutable
		// profile state instead of accidentally publishing stale GPU indices.
		GpuTileRegistrySnapshot.reset();
		GpuTileRegistry.reset();
		PublishedGpuTileRegistry = nullptr;
		PublishedGpuTileLocalGeneration = 0;
	}

	bool RebuildGpuTileRegistryLocked()
	{
		using namespace VoxelRenderer;
		auto registry = std::make_unique<GpuTileAssetRegistry>();
		GpuTileAssetRegistryError error = GpuTileAssetRegistryError::None;
		if(!registry->Initialize(BuildGpuTileDefaultLocked(), error)) {
			return false;
		}
		std::set<uint64_t> signatures;
		for(const auto& item : BgTileBumpMaps) signatures.insert(item.first);
		for(const auto& item : BgTileMaterialMaps) signatures.insert(item.first);
		for(const auto& item : BgTileTransforms) signatures.insert(item.first);
		for(const auto& item : BgTileModels) signatures.insert(item.first);
		const uint64_t frameSerial =
			GpuTileFrameSerial.load(std::memory_order_acquire) + 1;
		for(uint64_t signature : signatures) {
			GpuTileSourceTemplate occurrenceTemplate;
			const GpuTileAssetDescription description =
				BuildGpuTileDescriptionLocked(signature, occurrenceTemplate);
			GpuTileSourceBinding binding;
			if(!registry->BindSource(
				{ GpuTileSourceDomainBackground, signature },
				description,
				occurrenceTemplate,
				frameSerial,
				binding,
				error
			)) {
				return false;
			}
		}
		std::set<uint64_t> objectSignatures;
		for(const auto& item : ObjBumpMaps) objectSignatures.insert(item.first);
		for(const auto& item : ObjMaterialMaps) objectSignatures.insert(item.first);
		for(uint64_t signature : objectSignatures) {
			uint32_t width = 0;
			uint32_t height = 0;
			auto bump = ObjBumpMaps.find(signature);
			if(bump != ObjBumpMaps.end() && bump->second != nullptr) {
				width = std::max(width, bump->second->Width);
				height = std::max(height, bump->second->Height);
			}
			auto material = ObjMaterialMaps.find(signature);
			if(material != ObjMaterialMaps.end() && material->second != nullptr) {
				width = std::max(width, material->second->Width);
				height = std::max(height, material->second->Height);
			}
			const uint32_t pagesX = (width + 7) / 8;
			const uint32_t pagesY = (height + 7) / 8;
			for(uint32_t pageY = 0; pageY < pagesY; pageY++) {
				for(uint32_t pageX = 0; pageX < pagesX; pageX++) {
					GpuTileAssetDescription description;
					if(!BuildGpuObjPageDescriptionLocked(
						signature, pageX, pageY, description
					)) {
						continue;
					}
					GpuTileSourceTemplate occurrenceTemplate;
					occurrenceTemplate.RandomSeed =
						(uint32_t)(signature ^ (signature >> 32));
					occurrenceTemplate.Flags = description.Flags;
					GpuTileSourceBinding binding;
					if(!registry->BindSource(
						{ GpuTileObjectPageDomain(pageX, pageY), signature },
						description,
						occurrenceTemplate,
						frameSerial,
						binding,
						error
					)) {
						return false;
					}
				}
			}
		}
		if(!PublishGpuTileSnapshotLocked(*registry)) {
			return false;
		}
		GpuTileRegistry = std::move(registry);
		return true;
	}

	bool UpdateGpuTileSourceLocked(
		uint64_t signature,
		bool publishSnapshot
	)
	{
		using namespace VoxelRenderer;
		if(GpuTileRegistry == nullptr || GpuTileRegistrySnapshot == nullptr) {
			return RebuildGpuTileRegistryLocked();
		}
		GpuTileAssetRegistryError error = GpuTileAssetRegistryError::None;
		const uint64_t frameSerial =
			GpuTileFrameSerial.load(std::memory_order_acquire) + 1;
		if(!HasGpuTileSourceLocked(signature)) {
			GpuTileSourceBinding existing;
			if(GpuTileRegistry->TryGetSourceBinding(
				{ GpuTileSourceDomainBackground, signature }, existing
			)) {
				if(!GpuTileRegistry->RemoveSource(
					{ GpuTileSourceDomainBackground, signature }, frameSerial, error
				)) {
					return false;
				}
				GpuTileRetirementPending.store(true, std::memory_order_release);
			}
			return !publishSnapshot ||
				PublishGpuTileSnapshotLocked(*GpuTileRegistry);
		}
		GpuTileSourceTemplate occurrenceTemplate;
		const GpuTileAssetDescription description =
			BuildGpuTileDescriptionLocked(signature, occurrenceTemplate);
		GpuTileSourceBinding binding;
		const bool updated = GpuTileRegistry->BindSource(
			{ GpuTileSourceDomainBackground, signature },
			description,
			occurrenceTemplate,
			frameSerial,
			binding,
			error
		);
		if(!updated) return false;
		GpuTileRetirementPending.store(true, std::memory_order_release);
		return !publishSnapshot ||
			PublishGpuTileSnapshotLocked(*GpuTileRegistry);
	}

	bool UpdateGpuObjSourcesLocked(
		uint64_t signature,
		bool publishSnapshot
	)
	{
		using namespace VoxelRenderer;
		if(GpuTileRegistry == nullptr || GpuTileRegistrySnapshot == nullptr) {
			return RebuildGpuTileRegistryLocked();
		}
		const uint64_t frameSerial =
			GpuTileFrameSerial.load(std::memory_order_acquire) + 1;
		GpuTileAssetRegistryError error = GpuTileAssetRegistryError::None;
		bool mutated = false;
		// Full HardwareSprite rules are capped at 64x64, hence at most 8x8
		// independently interned pages. Iterating this fixed bound avoids a
		// global registry rebuild while also removing pages after a dimension
		// shrink.
		for(uint32_t pageY = 0; pageY < 8; pageY++) {
			for(uint32_t pageX = 0; pageX < 8; pageX++) {
				const GpuTileSourceKey source = {
					GpuTileObjectPageDomain(pageX, pageY), signature
				};
				GpuTileAssetDescription description;
				if(BuildGpuObjPageDescriptionLocked(
					signature, pageX, pageY, description
				)) {
					GpuTileSourceTemplate occurrenceTemplate;
					occurrenceTemplate.RandomSeed =
						(uint32_t)(signature ^ (signature >> 32));
					occurrenceTemplate.Flags = description.Flags;
					GpuTileSourceBinding binding;
					if(!GpuTileRegistry->BindSource(
						source, description, occurrenceTemplate, frameSerial,
						binding, error
					)) {
						return false;
					}
					mutated = true;
				} else {
					GpuTileSourceBinding existing;
					if(GpuTileRegistry->TryGetSourceBinding(source, existing)) {
						if(!GpuTileRegistry->RemoveSource(
							source, frameSerial, error
						)) {
							return false;
						}
						mutated = true;
					}
				}
			}
		}
		if(mutated) {
			GpuTileRetirementPending.store(true, std::memory_order_release);
		}
		return !publishSnapshot ||
			PublishGpuTileSnapshotLocked(*GpuTileRegistry);
	}

	bool PublishOrQueueGpuTileSourceLocked(
		uint64_t signature,
		ProfileRevisionCategory category
	)
	{
		if(GpuTileAssetUpdateActive) {
			GpuTileAssetUpdateSignatures.insert(signature);
			GpuTileAssetUpdateGeometry |=
				category == ProfileRevisionCategory::Geometry ||
				category == ProfileRevisionCategory::All;
			GpuTileAssetUpdateMaterial |=
				category == ProfileRevisionCategory::Material ||
				category == ProfileRevisionCategory::All;
			return true;
		}
		const bool updated = UpdateGpuTileSourceLocked(signature);
		if(!updated) InvalidateGpuTileRegistryLocked();
		AdvanceProfileAssetRevision(category);
		return updated;
	}
}

namespace VoxelRenderer
{
	using namespace ProfileInternal;

	bool BeginGpuTileAssetUpdate()
	{
		std::lock_guard<std::mutex> lock(ProfileMutex);
		if(ProfileUpdateActive || GpuTileAssetUpdateActive) return false;
		GpuTileAssetUpdateActive = true;
		GpuTileAssetUpdateSignatures.clear();
		GpuTileAssetUpdateObjSignatures.clear();
		GpuTileAssetUpdateGeometry = false;
		GpuTileAssetUpdateMaterial = false;
		GpuTileAssetUpdateModels = false;
		return true;
	}

	bool CommitGpuTileAssetUpdate()
	{
		std::lock_guard<std::mutex> lock(ProfileMutex);
		if(!GpuTileAssetUpdateActive || ProfileUpdateActive) return false;
		bool registryValid = true;
		for(uint64_t signature : GpuTileAssetUpdateSignatures) {
			if(!UpdateGpuTileSourceLocked(signature, false)) {
				registryValid = false;
				break;
			}
		}
		if(registryValid) {
			for(uint64_t signature : GpuTileAssetUpdateObjSignatures) {
				if(!UpdateGpuObjSourcesLocked(signature, false)) {
					registryValid = false;
					break;
				}
			}
		}
		if(registryValid && GpuTileRegistry != nullptr &&
			!PublishGpuTileSnapshotLocked(*GpuTileRegistry)) {
			registryValid = false;
		}
		if(!registryValid) InvalidateGpuTileRegistryLocked();
		if(GpuTileAssetUpdateModels) {
			ModelAssetRevision.fetch_add(1, std::memory_order_release);
		}
		AdvanceProfileAssetRevisions(
			GpuTileAssetUpdateGeometry,
			GpuTileAssetUpdateMaterial
		);
		GpuTileAssetUpdateActive = false;
		GpuTileAssetUpdateSignatures.clear();
		GpuTileAssetUpdateObjSignatures.clear();
		GpuTileAssetUpdateGeometry = false;
		GpuTileAssetUpdateMaterial = false;
		GpuTileAssetUpdateModels = false;
		return registryValid;
	}

	std::shared_ptr<const GpuTileAssetRegistrySnapshot>
		GetGpuTileAssetRegistrySnapshot()
	{
		std::lock_guard<std::mutex> lock(ProfileMutex);
		if(GpuTileRegistrySnapshot == nullptr &&
			!RebuildGpuTileRegistryLocked()) {
			InvalidateGpuTileRegistryLocked();
		}
		return GpuTileRegistrySnapshot;
	}

	GpuTileAssetRegistryStats GetGpuTileAssetRegistryStats()
	{
		std::lock_guard<std::mutex> lock(ProfileMutex);
		return GpuTileRegistry != nullptr
			? GpuTileRegistry->GetStats()
			: GpuTileAssetRegistryStats {};
	}

	void AdvanceGpuTileRegistryFrame()
	{
		const uint64_t completedFrameSerial =
			GpuTileFrameSerial.fetch_add(1, std::memory_order_acq_rel) + 1;
		if(!GpuTileRetirementPending.load(std::memory_order_acquire)) return;

		// Never make the render thread wait behind an editor transaction. Missing
		// this boundary is harmless; the next visual frame retries reclamation.
		std::unique_lock<std::mutex> lock(ProfileMutex, std::try_to_lock);
		if(!lock.owns_lock()) return;
		if(GpuTileRegistry == nullptr) {
			GpuTileRetirementPending.store(false, std::memory_order_release);
			return;
		}
		GpuTileAssetRegistryError error = GpuTileAssetRegistryError::None;
		if(!GpuTileRegistry->CollectRetired(completedFrameSerial, error)) return;
		const GpuTileAssetRegistryStats stats = GpuTileRegistry->GetStats();
		GpuTileRetirementPending.store(
			stats.RetiredAssetCount != 0 ||
			stats.RetiredDepthBlockCount != 0 ||
			stats.RetiredMaterialBlockCount != 0 ||
			stats.RetiredExtensionCount != 0,
			std::memory_order_release
		);
	}

	bool CollectGpuTileAssetRetired(uint64_t completedFrameSerial)
	{
		std::lock_guard<std::mutex> lock(ProfileMutex);
		if(GpuTileRegistry == nullptr) {
			return true;
		}
		GpuTileAssetRegistryError error = GpuTileAssetRegistryError::None;
		const bool collected =
			GpuTileRegistry->CollectRetired(completedFrameSerial, error);
		if(collected) {
			const GpuTileAssetRegistryStats stats = GpuTileRegistry->GetStats();
			GpuTileRetirementPending.store(
				stats.RetiredAssetCount != 0 ||
				stats.RetiredDepthBlockCount != 0 ||
				stats.RetiredMaterialBlockCount != 0 ||
				stats.RetiredExtensionCount != 0,
				std::memory_order_release
			);
		}
		return collected;
	}}

