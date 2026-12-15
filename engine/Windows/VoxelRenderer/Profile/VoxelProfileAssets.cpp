#include "Common.h"
#include "VoxelProfileSettingsInternal.h"

#include <cmath>

namespace VoxelRenderer
{
	using namespace ProfileInternal;

	bool ConfigureObjBumpMap(uint64_t signature, uint32_t width, uint32_t height, const float* depths, uint32_t count)
	{
		if(signature == 0 || width == 0 || height == 0 ||
			width > 64 || height > 64 || depths == nullptr ||
			(uint64_t)width * height != count) {
			return false;
		}
		for(uint32_t sampleIndex = 0; sampleIndex < count; sampleIndex++) {
			if(!std::isfinite(depths[sampleIndex]) || depths[sampleIndex] <= 0.0f) {
				return false;
			}
		}

		auto bumpMap = std::make_shared<ProfileObjBumpMap>();
		bumpMap->Signature = signature;
		bumpMap->Width = width;
		bumpMap->Height = height;
		bumpMap->Depths.assign(depths, depths + count);
		std::lock_guard<std::mutex> lock(ProfileMutex);
		if(ProfileUpdateActive) {
			StagedObjBumpMaps[signature] =
				std::move(bumpMap);
		} else {
			ObjBumpMaps[signature] = std::move(bumpMap);
			if(GpuTileAssetUpdateActive) {
				GpuTileAssetUpdateObjSignatures.insert(signature);
				GpuTileAssetUpdateGeometry = true;
			} else {
				if(!UpdateGpuObjSourcesLocked(signature)) {
					InvalidateGpuTileRegistryLocked();
				}
				AdvanceProfileAssetRevision(ProfileRevisionCategory::Geometry);
			}
		}
		return true;
	}

	std::shared_ptr<const ProfileObjBumpMap> GetObjBumpMap(uint64_t signature)
	{
		std::lock_guard<std::mutex> lock(ProfileMutex);
		auto bumpMap = ObjBumpMaps.find(signature);
		return bumpMap != ObjBumpMaps.end() ? bumpMap->second : nullptr;
	}

	bool ConfigureBgTileBumpMap(uint64_t signature, uint32_t width, uint32_t height, const float* depths, uint32_t count)
	{
		if(signature == 0 || width != 8 || height != 8 || depths == nullptr || count != 64) {
			return false;
		}
		for(uint32_t index = 0; index < count; index++) {
			if(!std::isfinite(depths[index]) || depths[index] <= 0.0f) {
				return false;
			}
		}
		auto bumpMap = std::make_shared<ProfileBackgroundBumpMap>();
		bumpMap->Width = width;
		bumpMap->Height = height;
		bumpMap->Depths.assign(depths, depths + count);
		std::lock_guard<std::mutex> lock(ProfileMutex);
		if(ProfileUpdateActive) {
			StagedBgTileBumpMaps[signature] =
				std::move(bumpMap);
		} else {
			BgTileBumpMaps[signature] = std::move(bumpMap);
			PublishOrQueueGpuTileSourceLocked(
				signature,
				ProfileRevisionCategory::Geometry
			);
		}
		return true;
	}

	std::shared_ptr<const ProfileBackgroundBumpMap> GetBgTileBumpMap(uint64_t signature)
	{
		std::lock_guard<std::mutex> lock(ProfileMutex);
		auto bumpMap = BgTileBumpMaps.find(signature);
		return bumpMap != BgTileBumpMaps.end() ? bumpMap->second : nullptr;
	}

	void GetBgTileAssets(
		uint64_t signature,
		std::shared_ptr<const ProfileBackgroundBumpMap>& bumpMap,
		std::shared_ptr<const ProfileMaterialMap>& materialMap,
		std::shared_ptr<const ProfileTileTransform>& transform
	)
	{
		std::lock_guard<std::mutex> lock(ProfileMutex);
		auto bump = BgTileBumpMaps.find(signature);
		auto material = BgTileMaterialMaps.find(signature);
		auto tileTransform = BgTileTransforms.find(signature);
		bumpMap = bump != BgTileBumpMaps.end() ? bump->second : nullptr;
		materialMap = material != BgTileMaterialMaps.end() ? material->second : nullptr;
		transform =
			tileTransform != BgTileTransforms.end()
				? tileTransform->second
				: nullptr;
	}

	bool ConfigureBgTileTransform(
		uint64_t signature,
		float pivotX,
		float pivotY,
		float rotation,
		bool hasPivot,
		float displace,
		float weight,
		float depthMultiplier,
		bool softEdges,
		uint32_t density,
		float randomness
	)
	{
		if(signature == 0 ||
			!std::isfinite(pivotX) ||
			!std::isfinite(pivotY) ||
			!std::isfinite(rotation) ||
			!std::isfinite(displace) ||
			!std::isfinite(weight) ||
			!std::isfinite(depthMultiplier) ||
			!std::isfinite(randomness) ||
			rotation < 0.0f || rotation > 1.0f ||
			displace < -64.0f || displace > 64.0f ||
			weight < 0.0f || weight > 64.0f ||
			depthMultiplier < 0.01f || depthMultiplier > 64.0f ||
			density < 1 || density > 4 ||
			randomness < 0.0f || randomness > 64.0f) {
			return false;
		}
		auto transform =
			std::make_shared<ProfileTileTransform>();
		transform->PivotX = pivotX;
		transform->PivotY = pivotY;
		transform->Rotation = rotation;
		transform->HasPivot = hasPivot;
		transform->Displace = displace;
		transform->Weight = weight;
		transform->DepthMultiplier = depthMultiplier;
		transform->SoftEdges = softEdges;
		transform->Density = density;
		transform->Randomness = randomness;
		std::lock_guard<std::mutex> lock(ProfileMutex);
		if(ProfileUpdateActive) {
			StagedBgTileTransforms[signature] =
				std::move(transform);
		} else {
			BgTileTransforms[signature] =
				std::move(transform);
			PublishOrQueueGpuTileSourceLocked(
				signature,
				ProfileRevisionCategory::Geometry
			);
		}
		return true;
	}

	bool ConfigureModelAsset(
		uint64_t assetId,
		const ProfileModelVertex* vertices,
		uint32_t vertexCount,
		uint32_t textureWidth,
		uint32_t textureHeight,
		const uint8_t* textureRgba,
		uint32_t textureByteCount
	)
	{
		if(assetId == 0 || vertices == nullptr || vertexCount == 0 ||
			vertexCount > 100000 || vertexCount % 3 != 0 ||
			textureWidth == 0 || textureHeight == 0 ||
			textureWidth > 2048 || textureHeight > 2048 ||
			textureRgba == nullptr ||
			(uint64_t)textureWidth * textureHeight * 4 != textureByteCount) {
			return false;
		}
		for(uint32_t index = 0; index < vertexCount; index++) {
			const ProfileModelVertex& vertex = vertices[index];
			for(float value : {
				vertex.Position[0], vertex.Position[1], vertex.Position[2],
				vertex.Normal[0], vertex.Normal[1], vertex.Normal[2],
				vertex.Uv[0], vertex.Uv[1]
			}) {
				if(!std::isfinite(value)) {
					return false;
				}
			}
		}
		auto asset = std::make_shared<ProfileModelAsset>();
		asset->AssetId = assetId;
		asset->TextureWidth = textureWidth;
		asset->TextureHeight = textureHeight;
		asset->Vertices.assign(vertices, vertices + vertexCount);
		asset->TextureRgba.assign(textureRgba, textureRgba + textureByteCount);
		std::lock_guard<std::mutex> lock(ProfileMutex);
		if(ProfileUpdateActive) {
			StagedModelAssets[assetId] = std::move(asset);
		} else {
			ModelAssets[assetId] = std::move(asset);
			if(GpuTileAssetUpdateActive) {
				GpuTileAssetUpdateGeometry = true;
				GpuTileAssetUpdateModels = true;
			} else {
				ModelAssetRevision.fetch_add(1, std::memory_order_release);
				AdvanceProfileAssetRevision(ProfileRevisionCategory::Geometry);
			}
		}
		return true;
	}

	std::shared_ptr<const ProfileModelAsset> GetModelAsset(uint64_t assetId)
	{
		std::lock_guard<std::mutex> lock(ProfileMutex);
		auto asset = ModelAssets.find(assetId);
		return asset != ModelAssets.end() ? asset->second : nullptr;
	}

	uint64_t GetModelAssetRevision()
	{
		return ModelAssetRevision.load(std::memory_order_acquire);
	}

	bool ConfigureBgTileModel(
		uint64_t signature,
		uint64_t assetId,
		float clipOffsetX,
		float clipOffsetY,
		float translationX,
		float translationY,
		float translationZ,
		float rotationX,
		float rotationY,
		float rotationZ,
		float scale
	)
	{
		if(signature == 0) {
			return false;
		}
		std::lock_guard<std::mutex> lock(ProfileMutex);
		auto& destination = ProfileUpdateActive ? StagedBgTileModels : BgTileModels;
		if(assetId == 0) {
			destination.erase(signature);
			if(!ProfileUpdateActive) {
				PublishOrQueueGpuTileSourceLocked(
					signature,
					ProfileRevisionCategory::Geometry
				);
			}
			return true;
		}
		const float values[] = {
			clipOffsetX, clipOffsetY,
			translationX, translationY, translationZ,
			rotationX, rotationY, rotationZ, scale
		};
		for(float value : values) {
			if(!std::isfinite(value)) {
				return false;
			}
		}
		const auto& assets = ProfileUpdateActive ? StagedModelAssets : ModelAssets;
		if(scale < 0.0001f || scale > 4096.0f || assets.find(assetId) == assets.end()) {
			return false;
		}
		auto model = std::make_shared<ProfileTileModel>();
		model->AssetId = assetId;
		model->ClipOffsetX = clipOffsetX;
		model->ClipOffsetY = clipOffsetY;
		model->Translation[0] = translationX;
		model->Translation[1] = translationY;
		model->Translation[2] = translationZ;
		model->RotationDegrees[0] = rotationX;
		model->RotationDegrees[1] = rotationY;
		model->RotationDegrees[2] = rotationZ;
		model->Scale = scale;
		destination[signature] = std::move(model);
		if(!ProfileUpdateActive) {
			PublishOrQueueGpuTileSourceLocked(
				signature,
				ProfileRevisionCategory::Geometry
			);
		}
		return true;
	}

	std::shared_ptr<const ProfileTileModel> GetBgTileModel(uint64_t signature)
	{
		std::lock_guard<std::mutex> lock(ProfileMutex);
		auto model = BgTileModels.find(signature);
		return model != BgTileModels.end() ? model->second : nullptr;
	}

	bool ConfigureObjMaterialMap(
		uint64_t signature, uint32_t width, uint32_t height,
		const uint32_t* values, uint32_t count
	)
	{
		if(signature == 0 || width == 0 || height == 0 ||
			width > 64 || height > 64 || values == nullptr ||
			(uint64_t)width * height != count) {
			return false;
		}
		auto materialMap = std::make_shared<ProfileMaterialMap>();
		materialMap->Signature = signature;
		materialMap->Width = width;
		materialMap->Height = height;
		materialMap->PackedValues.assign(values, values + count);
		std::lock_guard<std::mutex> lock(ProfileMutex);
		if(ProfileUpdateActive) {
			StagedObjMaterialMaps[signature] =
				std::move(materialMap);
		} else {
			ObjMaterialMaps[signature] =
				std::move(materialMap);
			if(GpuTileAssetUpdateActive) {
				GpuTileAssetUpdateObjSignatures.insert(signature);
				GpuTileAssetUpdateMaterial = true;
			} else {
				if(!UpdateGpuObjSourcesLocked(signature)) {
					InvalidateGpuTileRegistryLocked();
				}
				AdvanceProfileAssetRevision(ProfileRevisionCategory::Material);
			}
		}
		return true;
	}

	std::shared_ptr<const ProfileMaterialMap> GetObjMaterialMap(uint64_t signature)
	{
		std::lock_guard<std::mutex> lock(ProfileMutex);
		auto materialMap = ObjMaterialMaps.find(signature);
		return materialMap != ObjMaterialMaps.end() ? materialMap->second : nullptr;
	}

	bool ConfigureObjFaceMasks(
		uint64_t signature,
		uint32_t width,
		uint32_t height,
		const uint8_t* masks,
		uint32_t count
	)
	{
		if(signature == 0 || width == 0 || height == 0 ||
			masks == nullptr || (uint64_t)width * height != count) {
			return false;
		}
		for(uint32_t index = 0; index < count; index++) {
			if((masks[index] & ~0x3FU) != 0) {
				return false;
			}
		}
		auto surface = std::make_shared<ProfileFaceMaskMap>();
		surface->Signature = signature;
		surface->Width = width;
		surface->Height = height;
		surface->Masks.assign(masks, masks + count);
		std::lock_guard<std::mutex> lock(ProfileMutex);
		if(ProfileUpdateActive) {
			StagedObjFaceMasks[signature] = std::move(surface);
		} else {
			ObjFaceMasks[signature] = std::move(surface);
			if(GpuTileAssetUpdateActive) {
				GpuTileAssetUpdateGeometry = true;
			} else {
				AdvanceProfileAssetRevision(ProfileRevisionCategory::Geometry);
			}
		}
		return true;
	}

	std::shared_ptr<const ProfileFaceMaskMap> GetObjFaceMasks(
		uint64_t signature
	)
	{
		std::lock_guard<std::mutex> lock(ProfileMutex);
		auto surface = ObjFaceMasks.find(signature);
		return surface != ObjFaceMasks.end()
			? surface->second
			: nullptr;
	}

	void GetObjAssets(
		uint64_t signature,
		std::shared_ptr<const ProfileObjBumpMap>& bumpMap,
		std::shared_ptr<const ProfileMaterialMap>& materialMap
	)
	{
		std::lock_guard<std::mutex> lock(ProfileMutex);
		auto bump = ObjBumpMaps.find(signature);
		auto material = ObjMaterialMaps.find(signature);
		bumpMap = bump != ObjBumpMaps.end() ? bump->second : nullptr;
		materialMap = material != ObjMaterialMaps.end() ? material->second : nullptr;
	}

	bool ConfigureBgTileMaterialMap(
		uint64_t signature,
		uint32_t width,
		uint32_t height,
		const uint32_t* values,
		uint32_t count
	)
	{
		if(signature == 0 || width != 8 || height != 8 || values == nullptr || count != 64) {
			return false;
		}
		auto materialMap = std::make_shared<ProfileMaterialMap>();
		materialMap->Signature = signature;
		materialMap->Width = width;
		materialMap->Height = height;
		materialMap->PackedValues.assign(values, values + count);
		std::lock_guard<std::mutex> lock(ProfileMutex);
		if(ProfileUpdateActive) {
			StagedBgTileMaterialMaps[signature] =
				std::move(materialMap);
		} else {
			BgTileMaterialMaps[signature] =
				std::move(materialMap);
			PublishOrQueueGpuTileSourceLocked(
				signature,
				ProfileRevisionCategory::Material
			);
		}
		return true;
	}

	std::shared_ptr<const ProfileMaterialMap> GetBgTileMaterialMap(uint64_t signature)
	{
		std::lock_guard<std::mutex> lock(ProfileMutex);
		auto materialMap = BgTileMaterialMaps.find(signature);
		return materialMap != BgTileMaterialMaps.end() ? materialMap->second : nullptr;
	}

	bool ConfigureBgTileFaceMasks(
		uint64_t signature,
		uint32_t width,
		uint32_t height,
		const uint8_t* masks,
		uint32_t count
	)
	{
		if(signature == 0 || width != 8 || height != 8 ||
			masks == nullptr || count != 64) {
			return false;
		}
		for(uint32_t index = 0; index < count; index++) {
			if((masks[index] & ~0x3FU) != 0) {
				return false;
			}
		}
		auto surface = std::make_shared<ProfileFaceMaskMap>();
		surface->Signature = signature;
		surface->Width = width;
		surface->Height = height;
		surface->Masks.assign(masks, masks + count);
		std::lock_guard<std::mutex> lock(ProfileMutex);
		if(ProfileUpdateActive) {
			StagedBgTileFaceMasks[signature] = std::move(surface);
		} else {
			BgTileFaceMasks[signature] = std::move(surface);
			if(GpuTileAssetUpdateActive) {
				GpuTileAssetUpdateGeometry = true;
			} else {
				AdvanceProfileAssetRevision(ProfileRevisionCategory::Geometry);
			}
		}
		return true;
	}

	std::shared_ptr<const ProfileFaceMaskMap> GetBgTileFaceMasks(
		uint64_t signature
	)
	{
		std::lock_guard<std::mutex> lock(ProfileMutex);
		auto surface = BgTileFaceMasks.find(signature);
		return surface != BgTileFaceMasks.end()
			? surface->second
			: nullptr;
	}

}

