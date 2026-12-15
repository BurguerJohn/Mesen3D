using SkiaSharp;
using System;
using System.Buffers.Binary;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Numerics;
using System.Runtime.InteropServices;
using System.Security.Cryptography;
using System.Text;
using System.Text.Json;

namespace Mesen.Voxel
{
	[StructLayout(LayoutKind.Sequential, Pack = 4)]
	public struct VoxelGlbVertex
	{
		public float X;
		public float Y;
		public float Z;
		public float NormalX;
		public float NormalY;
		public float NormalZ;
		public float U;
		public float V;
	}

	public sealed class VoxelGlbModel
	{
		public UInt64 AssetId { get; init; }
		public string Sha256 { get; init; } = "";
		public VoxelGlbVertex[] Vertices { get; init; } = Array.Empty<VoxelGlbVertex>();
		public byte[] TextureRgba { get; init; } = Array.Empty<byte>();
		public int TextureWidth { get; init; }
		public int TextureHeight { get; init; }
		public Vector3 BoundsMin { get; init; }
		public Vector3 BoundsMax { get; init; }
	}

	// Deliberately small GLB 2.0 loader for the first authoring slice. It accepts
	// static triangle meshes with embedded buffers/images and base-color
	// materials. Materials are packed into one atlas so the renderer can keep a
	// single texture and draw call. Unsupported animation/skinning features fail
	// loudly.
	public static class VoxelGlbLoader
	{
		private const UInt32 GlbMagic = 0x46546C67;
		private const UInt32 JsonChunk = 0x4E4F534A;
		private const UInt32 BinChunk = 0x004E4942;
		private const int MaximumFileBytes = 64 * 1024 * 1024;
		private const int MaximumVertices = 100_000;
		private const int MaximumTextureSize = 2048;
		private const int MaximumSourceTextureSize = 4096;

		private readonly record struct BufferView(int Offset, int Length, int Stride);
		private readonly record struct Accessor(int View, int Offset, int ComponentType, int Count, string Type, bool Normalized);
		private readonly record struct MaterialRegion(int X, int Y, int Width, int Height);

		private sealed class MaterialImage
		{
			public int Material { get; init; }
			public int Width { get; init; }
			public int Height { get; init; }
			public byte[] Rgba { get; init; } = Array.Empty<byte>();
			public int X { get; set; }
			public int Y { get; set; }
		}

		public static VoxelGlbModel Load(string path)
		{
			byte[] file = File.ReadAllBytes(path);
			if(file.Length < 20 || file.Length > MaximumFileBytes) {
				throw new InvalidDataException($"GLB size must be between 20 bytes and {MaximumFileBytes / (1024 * 1024)} MiB.");
			}
			ReadOnlySpan<byte> span = file;
			if(BinaryPrimitives.ReadUInt32LittleEndian(span) != GlbMagic ||
				BinaryPrimitives.ReadUInt32LittleEndian(span[4..]) != 2 ||
				BinaryPrimitives.ReadUInt32LittleEndian(span[8..]) != file.Length) {
				throw new InvalidDataException("Only a valid GLB 2.0 container is supported.");
			}
			ReadOnlyMemory<byte> jsonBytes = default;
			ReadOnlyMemory<byte> binBytes = default;
			int cursor = 12;
			while(cursor + 8 <= file.Length) {
				int length = checked((int)BinaryPrimitives.ReadUInt32LittleEndian(span[cursor..]));
				UInt32 type = BinaryPrimitives.ReadUInt32LittleEndian(span[(cursor + 4)..]);
				cursor += 8;
				if(length < 0 || cursor + length > file.Length) {
					throw new InvalidDataException("GLB contains a truncated chunk.");
				}
				if(type == JsonChunk && jsonBytes.IsEmpty) {
					jsonBytes = file.AsMemory(cursor, length);
				} else if(type == BinChunk && binBytes.IsEmpty) {
					binBytes = file.AsMemory(cursor, length);
				}
				cursor += length;
			}
			if(jsonBytes.IsEmpty || binBytes.IsEmpty) {
				throw new InvalidDataException("GLB must contain one JSON chunk and one embedded BIN chunk.");
			}

			using JsonDocument document = JsonDocument.Parse(jsonBytes);
			JsonElement root = document.RootElement;
			if(root.TryGetProperty("skins", out JsonElement skins) && skins.GetArrayLength() != 0 ||
				root.TryGetProperty("animations", out JsonElement animations) && animations.GetArrayLength() != 0) {
				throw new InvalidDataException("The initial GLB importer supports static models only (no skinning or animation). ");
			}
			if(!root.TryGetProperty("buffers", out JsonElement buffers) ||
				buffers.ValueKind != JsonValueKind.Array || buffers.GetArrayLength() != 1 ||
				buffers[0].TryGetProperty("uri", out _)) {
				throw new InvalidDataException("GLB must use exactly one embedded binary buffer.");
			}

			BufferView[] views = ReadBufferViews(root, binBytes.Length);
			Accessor[] accessors = ReadAccessors(root, views.Length);
			JsonElement meshes = RequireArray(root, "meshes");
			HashSet<int> usedMaterials = new();
			int materialCount = root.TryGetProperty("materials", out JsonElement materialDefinitions) &&
				materialDefinitions.ValueKind == JsonValueKind.Array
					? materialDefinitions.GetArrayLength() : 0;
			foreach(var (meshIndex, _) in EnumerateSceneMeshes(root)) {
				if(meshIndex < 0 || meshIndex >= meshes.GetArrayLength()) {
					throw new InvalidDataException("A GLB node references an invalid mesh.");
				}
				foreach(JsonElement primitive in RequireArray(meshes[meshIndex], "primitives").EnumerateArray()) {
					int material = primitive.TryGetProperty("material", out JsonElement materialElement)
						? materialElement.GetInt32() : -1;
					usedMaterials.Add(material);
				}
			}
			if(usedMaterials.Count == 0) {
				usedMaterials.Add(-1);
			}
			foreach(int material in usedMaterials) {
				if(material < -1 || material >= materialCount) {
					throw new InvalidDataException("A GLB primitive references an invalid material.");
				}
			}
			(int textureWidth, int textureHeight, byte[] textureRgba,
				Dictionary<int, MaterialRegion> materialRegions) =
				BuildMaterialAtlas(root, views, binBytes.Span, usedMaterials);
			List<VoxelGlbVertex> vertices = new();
			Matrix4x4 axisConversion = Matrix4x4.CreateScale(1.0f, -1.0f, 1.0f);
			foreach((int meshIndex, Matrix4x4 nodeTransform) in EnumerateSceneMeshes(root)) {
				if(meshIndex < 0 || meshIndex >= meshes.GetArrayLength()) {
					throw new InvalidDataException("A GLB node references an invalid mesh.");
				}
				JsonElement primitives = RequireArray(meshes[meshIndex], "primitives");
				foreach(JsonElement primitive in primitives.EnumerateArray()) {
					if(primitive.TryGetProperty("targets", out _)) {
						throw new InvalidDataException("The initial GLB importer does not support morph targets.");
					}
					int mode = primitive.TryGetProperty("mode", out JsonElement modeElement) ? modeElement.GetInt32() : 4;
					if(mode != 4) {
						throw new InvalidDataException("Only TRIANGLES GLB primitives are supported.");
					}
					int material = primitive.TryGetProperty("material", out JsonElement materialElement)
						? materialElement.GetInt32() : -1;
					if(!materialRegions.TryGetValue(material, out MaterialRegion materialRegion)) {
						throw new InvalidDataException("GLB material selection changed while decoding the active scene.");
					}
					JsonElement attributes = primitive.GetProperty("attributes");
					int positionAccessor = attributes.GetProperty("POSITION").GetInt32();
					int normalAccessor = attributes.TryGetProperty("NORMAL", out JsonElement normalElement)
						? normalElement.GetInt32() : -1;
					int uvAccessor = attributes.TryGetProperty("TEXCOORD_0", out JsonElement uvElement)
						? uvElement.GetInt32() : -1;
					Vector3[] positions = ReadVector3(accessors, views, binBytes.Span, positionAccessor, "POSITION");
					Vector3[]? normals = normalAccessor >= 0
						? ReadVector3(accessors, views, binBytes.Span, normalAccessor, "NORMAL") : null;
					Vector2[]? texcoords = uvAccessor >= 0
						? ReadVector2(accessors, views, binBytes.Span, uvAccessor, "TEXCOORD_0") : null;
					if(normals != null && normals.Length != positions.Length ||
						texcoords != null && texcoords.Length != positions.Length) {
						throw new InvalidDataException("GLB primitive attributes have inconsistent counts.");
					}
					UInt32[] indices = primitive.TryGetProperty("indices", out JsonElement indexElement)
						? ReadIndices(accessors, views, binBytes.Span, indexElement.GetInt32())
						: Enumerable.Range(0, positions.Length).Select(value => (UInt32)value).ToArray();
					if(indices.Length % 3 != 0) {
						throw new InvalidDataException("GLB triangle index count is not divisible by three.");
					}
					Matrix4x4 world = nodeTransform * axisConversion;
					if(!Matrix4x4.Invert(world, out Matrix4x4 inverse)) {
						throw new InvalidDataException("GLB contains a non-invertible node transform.");
					}
					Matrix4x4 normalMatrix = Matrix4x4.Transpose(inverse);
					for(int triangle = 0; triangle < indices.Length; triangle += 3) {
						// Y inversion changes handedness, so reverse the winding here.
						UInt32[] tri = { indices[triangle], indices[triangle + 2], indices[triangle + 1] };
						if(tri.Any(index => index >= positions.Length)) {
							throw new InvalidDataException("GLB primitive contains an out-of-range index.");
						}
						Vector3 a = Vector3.Transform(positions[tri[0]], world);
						Vector3 b = Vector3.Transform(positions[tri[1]], world);
						Vector3 c = Vector3.Transform(positions[tri[2]], world);
						Vector3 faceCross = Vector3.Cross(b - a, c - a);
						if(!float.IsFinite(faceCross.LengthSquared()) || faceCross.LengthSquared() <= 0.000000000001f) {
							throw new InvalidDataException("GLB contains a degenerate or non-finite triangle.");
						}
						Vector3 faceNormal = Vector3.Normalize(faceCross);
						for(int corner = 0; corner < 3; corner++) {
							int index = checked((int)tri[corner]);
							Vector3 position = corner == 0 ? a : corner == 1 ? b : c;
							Vector3 transformedNormal = normals == null
								? faceNormal : Vector3.TransformNormal(normals[index], normalMatrix);
							if(!float.IsFinite(transformedNormal.LengthSquared()) ||
								transformedNormal.LengthSquared() <= 0.000000000001f) {
								throw new InvalidDataException("GLB contains a zero or non-finite normal.");
							}
							Vector3 normal = Vector3.Normalize(transformedNormal);
							Vector2 uv = RemapUvToAtlas(texcoords?[index] ?? Vector2.Zero,
								materialRegion, textureWidth, textureHeight);
							vertices.Add(new VoxelGlbVertex {
								X = position.X, Y = position.Y, Z = position.Z,
								NormalX = normal.X, NormalY = normal.Y, NormalZ = normal.Z,
								U = uv.X, V = uv.Y
							});
						}
						if(vertices.Count > MaximumVertices) {
							throw new InvalidDataException($"GLB exceeds the {MaximumVertices:N0}-vertex authoring limit.");
						}
					}
				}
			}
			if(vertices.Count == 0) {
				throw new InvalidDataException("GLB does not contain any visible triangles in its active scene.");
			}
			Vector3 minimum = new(float.PositiveInfinity);
			Vector3 maximum = new(float.NegativeInfinity);
			foreach(VoxelGlbVertex vertex in vertices) {
				minimum = Vector3.Min(minimum, new Vector3(vertex.X, vertex.Y, vertex.Z));
				maximum = Vector3.Max(maximum, new Vector3(vertex.X, vertex.Y, vertex.Z));
			}
			byte[] hash = SHA256.HashData(file);
			return new VoxelGlbModel {
				AssetId = BinaryPrimitives.ReadUInt64LittleEndian(hash),
				Sha256 = Convert.ToHexString(hash).ToLowerInvariant(),
				Vertices = vertices.ToArray(),
				TextureRgba = textureRgba,
				TextureWidth = textureWidth,
				TextureHeight = textureHeight,
				BoundsMin = minimum,
				BoundsMax = maximum
			};
		}

		private static BufferView[] ReadBufferViews(JsonElement root, int binaryLength)
		{
			JsonElement array = RequireArray(root, "bufferViews");
			return array.EnumerateArray().Select(view => {
				if(view.TryGetProperty("buffer", out JsonElement buffer) && buffer.GetInt32() != 0) {
					throw new InvalidDataException("A bufferView references a non-embedded buffer.");
				}
				int offset = view.TryGetProperty("byteOffset", out JsonElement offsetElement) ? offsetElement.GetInt32() : 0;
				int length = view.GetProperty("byteLength").GetInt32();
				int stride = view.TryGetProperty("byteStride", out JsonElement strideElement) ? strideElement.GetInt32() : 0;
				if(offset < 0 || length < 0 || offset > binaryLength - length || stride < 0 || stride > 252) {
					throw new InvalidDataException("GLB contains an invalid bufferView range or stride.");
				}
				return new BufferView(offset, length, stride);
			}).ToArray();
		}

		private static Accessor[] ReadAccessors(JsonElement root, int viewCount)
		{
			JsonElement array = RequireArray(root, "accessors");
			return array.EnumerateArray().Select(accessor => {
				if(accessor.TryGetProperty("sparse", out _)) {
					throw new InvalidDataException("Sparse GLB accessors are not supported.");
				}
				int view = accessor.GetProperty("bufferView").GetInt32();
				if(view < 0 || view >= viewCount) {
					throw new InvalidDataException("GLB accessor references an invalid bufferView.");
				}
				int offset = accessor.TryGetProperty("byteOffset", out JsonElement offsetElement)
					? offsetElement.GetInt32() : 0;
				int count = accessor.GetProperty("count").GetInt32();
				if(offset < 0 || count < 0) {
					throw new InvalidDataException("GLB accessor contains a negative offset or count.");
				}
				return new Accessor(
					view,
					offset,
					accessor.GetProperty("componentType").GetInt32(),
					count,
					accessor.GetProperty("type").GetString() ?? "",
					accessor.TryGetProperty("normalized", out JsonElement normalized) && normalized.GetBoolean()
				);
			}).ToArray();
		}

		private static Vector3[] ReadVector3(Accessor[] accessors, BufferView[] views, ReadOnlySpan<byte> data, int accessorIndex, string semantic)
		{
			Accessor accessor = GetAccessor(accessors, accessorIndex);
			if(accessor.Type != "VEC3" || accessor.ComponentType != 5126 || accessor.Normalized) {
				throw new InvalidDataException($"{semantic} must be a non-normalized FLOAT VEC3 accessor.");
			}
			Vector3[] output = new Vector3[accessor.Count];
			for(int index = 0; index < output.Length; index++) {
				ReadOnlySpan<byte> item = GetItem(data, views[accessor.View], accessor, index, 12);
				output[index] = new Vector3(ReadFloat(item), ReadFloat(item[4..]), ReadFloat(item[8..]));
			}
			return output;
		}

		private static Vector2[] ReadVector2(Accessor[] accessors, BufferView[] views, ReadOnlySpan<byte> data, int accessorIndex, string semantic)
		{
			Accessor accessor = GetAccessor(accessors, accessorIndex);
			if(accessor.Type != "VEC2") {
				throw new InvalidDataException($"{semantic} must be a VEC2 accessor.");
			}
			Vector2[] output = new Vector2[accessor.Count];
			for(int index = 0; index < output.Length; index++) {
				ReadOnlySpan<byte> item;
				switch(accessor.ComponentType) {
					case 5126:
						item = GetItem(data, views[accessor.View], accessor, index, 8);
						output[index] = new Vector2(ReadFloat(item), ReadFloat(item[4..]));
						break;
					case 5121 when accessor.Normalized:
						item = GetItem(data, views[accessor.View], accessor, index, 2);
						output[index] = new Vector2(item[0] / 255.0f, item[1] / 255.0f);
						break;
					case 5123 when accessor.Normalized:
						item = GetItem(data, views[accessor.View], accessor, index, 4);
						output[index] = new Vector2(
							BinaryPrimitives.ReadUInt16LittleEndian(item) / 65535.0f,
							BinaryPrimitives.ReadUInt16LittleEndian(item[2..]) / 65535.0f);
						break;
					default:
						throw new InvalidDataException($"{semantic} uses an unsupported component type.");
				}
			}
			return output;
		}

		private static UInt32[] ReadIndices(Accessor[] accessors, BufferView[] views, ReadOnlySpan<byte> data, int accessorIndex)
		{
			Accessor accessor = GetAccessor(accessors, accessorIndex);
			if(accessor.Type != "SCALAR" || accessor.Normalized) {
				throw new InvalidDataException("Triangle indices must use a non-normalized SCALAR accessor.");
			}
			int size = accessor.ComponentType switch { 5121 => 1, 5123 => 2, 5125 => 4, _ => 0 };
			if(size == 0) {
				throw new InvalidDataException("Triangle indices must use UBYTE, USHORT, or UINT components.");
			}
			UInt32[] output = new UInt32[accessor.Count];
			for(int index = 0; index < output.Length; index++) {
				ReadOnlySpan<byte> item = GetItem(data, views[accessor.View], accessor, index, size);
				output[index] = size switch {
					1 => item[0],
					2 => BinaryPrimitives.ReadUInt16LittleEndian(item),
					_ => BinaryPrimitives.ReadUInt32LittleEndian(item)
				};
			}
			return output;
		}

		private static IEnumerable<(int Mesh, Matrix4x4 Transform)> EnumerateSceneMeshes(JsonElement root)
		{
			JsonElement nodes = RequireArray(root, "nodes");
			JsonElement scenes = RequireArray(root, "scenes");
			int sceneIndex = root.TryGetProperty("scene", out JsonElement scene) ? scene.GetInt32() : 0;
			if(sceneIndex < 0 || sceneIndex >= scenes.GetArrayLength()) {
				throw new InvalidDataException("GLB has an invalid active scene.");
			}
			HashSet<int> stack = new();
			IEnumerable<(int, Matrix4x4)> Walk(int nodeIndex, Matrix4x4 parent)
			{
				if(nodeIndex < 0 || nodeIndex >= nodes.GetArrayLength() || !stack.Add(nodeIndex)) {
					throw new InvalidDataException("GLB node graph is invalid or cyclic.");
				}
				JsonElement node = nodes[nodeIndex];
				Matrix4x4 world = ReadNodeTransform(node) * parent;
				if(node.TryGetProperty("mesh", out JsonElement mesh)) {
					yield return (mesh.GetInt32(), world);
				}
				if(node.TryGetProperty("children", out JsonElement children)) {
					foreach(JsonElement child in children.EnumerateArray()) {
						foreach((int childMesh, Matrix4x4 childTransform) in Walk(child.GetInt32(), world)) {
							yield return (childMesh, childTransform);
						}
					}
				}
				stack.Remove(nodeIndex);
			}
			foreach(JsonElement node in RequireArray(scenes[sceneIndex], "nodes").EnumerateArray()) {
				foreach((int mesh, Matrix4x4 transform) in Walk(node.GetInt32(), Matrix4x4.Identity)) {
					yield return (mesh, transform);
				}
			}
		}

		private static Matrix4x4 ReadNodeTransform(JsonElement node)
		{
			if(node.TryGetProperty("matrix", out JsonElement matrix)) {
				float[] values = matrix.EnumerateArray().Select(value => value.GetSingle()).ToArray();
				if(values.Length != 16 || values.Any(value => !float.IsFinite(value))) {
					throw new InvalidDataException("GLB node matrix must contain 16 finite values.");
				}
				return new Matrix4x4(
					values[0], values[1], values[2], values[3],
					values[4], values[5], values[6], values[7],
					values[8], values[9], values[10], values[11],
					values[12], values[13], values[14], values[15]);
			}
			Vector3 scale = ReadVector(node, "scale", new Vector3(1.0f));
			Vector3 translation = ReadVector(node, "translation", Vector3.Zero);
			Quaternion rotation = Quaternion.Identity;
			if(node.TryGetProperty("rotation", out JsonElement rotationElement)) {
				float[] values = rotationElement.EnumerateArray().Select(value => value.GetSingle()).ToArray();
				if(values.Length != 4 || values.Any(value => !float.IsFinite(value))) {
					throw new InvalidDataException("GLB node rotation must contain four finite values.");
				}
				rotation = new Quaternion(values[0], values[1], values[2], values[3]);
				if(rotation.LengthSquared() <= 0.000000000001f) {
					throw new InvalidDataException("GLB node rotation quaternion cannot be zero.");
				}
				rotation = Quaternion.Normalize(rotation);
			}
			return Matrix4x4.CreateScale(scale) * Matrix4x4.CreateFromQuaternion(rotation) * Matrix4x4.CreateTranslation(translation);
		}

		private static Vector3 ReadVector(JsonElement owner, string name, Vector3 fallback)
		{
			if(!owner.TryGetProperty(name, out JsonElement element)) {
				return fallback;
			}
			float[] values = element.EnumerateArray().Select(value => value.GetSingle()).ToArray();
			if(values.Length != 3 || values.Any(value => !float.IsFinite(value))) {
				throw new InvalidDataException($"GLB node {name} must contain three finite values.");
			}
			return new Vector3(values[0], values[1], values[2]);
		}

		private static (int Width, int Height, byte[] Rgba, Dictionary<int, MaterialRegion> Regions)
			BuildMaterialAtlas(
				JsonElement root,
				BufferView[] views,
				ReadOnlySpan<byte> binary,
				IEnumerable<int> usedMaterials
			)
		{
			List<MaterialImage> images = new();
			foreach(int material in usedMaterials.OrderBy(value => value)) {
				(int width, int height, byte[] rgba, Vector4 factor) =
					ReadBaseColor(root, views, binary, material);
				ApplyBaseColor(rgba, factor);
				images.Add(new MaterialImage {
					Material = material,
					Width = width,
					Height = height,
					Rgba = rgba
				});
			}

			// A height-sorted shelf pack is deterministic and keeps the authoring
			// path bounded. Half-texel UV remapping below prevents filtering from
			// sampling a neighboring material without adding atlas padding.
			int x = 0;
			int y = 0;
			int rowHeight = 0;
			int atlasWidth = 0;
			foreach(MaterialImage image in images
				.OrderByDescending(image => image.Height)
				.ThenByDescending(image => image.Width)
				.ThenBy(image => image.Material)) {
				if(x > 0 && x + image.Width > MaximumTextureSize) {
					x = 0;
					y = checked(y + rowHeight);
					rowHeight = 0;
				}
				if(image.Width > MaximumTextureSize || y > MaximumTextureSize - image.Height) {
					throw new InvalidDataException(
						$"GLB material textures do not fit in the {MaximumTextureSize}x{MaximumTextureSize} atlas.");
				}
				image.X = x;
				image.Y = y;
				x = checked(x + image.Width);
				rowHeight = Math.Max(rowHeight, image.Height);
				atlasWidth = Math.Max(atlasWidth, x);
			}
			int atlasHeight = checked(y + rowHeight);
			if(atlasWidth <= 0 || atlasHeight <= 0) {
				throw new InvalidDataException("GLB does not define a usable material.");
			}

			byte[] atlas = new byte[checked(atlasWidth * atlasHeight * 4)];
			Dictionary<int, MaterialRegion> regions = new();
			foreach(MaterialImage image in images) {
				for(int row = 0; row < image.Height; row++) {
					Buffer.BlockCopy(
						image.Rgba,
						row * image.Width * 4,
						atlas,
						((image.Y + row) * atlasWidth + image.X) * 4,
						image.Width * 4
					);
				}
				regions.Add(image.Material,
					new MaterialRegion(image.X, image.Y, image.Width, image.Height));
			}
			return (atlasWidth, atlasHeight, atlas, regions);
		}

		private static Vector2 RemapUvToAtlas(Vector2 uv, MaterialRegion region, int atlasWidth, int atlasHeight)
		{
			if(!float.IsFinite(uv.X) || !float.IsFinite(uv.Y)) {
				throw new InvalidDataException("GLB contains non-finite texture coordinates.");
			}
			float sourceU = Math.Clamp(uv.X, 0.0f, 1.0f);
			float sourceV = Math.Clamp(uv.Y, 0.0f, 1.0f);
			float atlasX = region.X + 0.5f + sourceU * Math.Max(0, region.Width - 1);
			float atlasY = region.Y + 0.5f + sourceV * Math.Max(0, region.Height - 1);
			return new Vector2(atlasX / atlasWidth, atlasY / atlasHeight);
		}

		private static (int Width, int Height, byte[] Rgba, Vector4 Factor) ReadBaseColor(
			JsonElement root,
			BufferView[] views,
			ReadOnlySpan<byte> binary,
			int materialIndex
		)
		{
			Vector4 factor = Vector4.One;
			int textureIndex = -1;
			if(materialIndex >= 0 && root.TryGetProperty("materials", out JsonElement materials) &&
				materials[materialIndex].TryGetProperty("pbrMetallicRoughness", out JsonElement pbr)) {
				if(pbr.TryGetProperty("baseColorFactor", out JsonElement factorElement)) {
					float[] values = factorElement.EnumerateArray().Select(value => value.GetSingle()).ToArray();
					if(values.Length != 4 || values.Any(value => !float.IsFinite(value))) {
						throw new InvalidDataException("GLB baseColorFactor must contain four finite values.");
					}
					factor = new Vector4(values[0], values[1], values[2], values[3]);
				}
				if(pbr.TryGetProperty("baseColorTexture", out JsonElement texture)) {
					textureIndex = texture.GetProperty("index").GetInt32();
				}
			}
			if(textureIndex < 0) {
				return (1, 1, new byte[] { 255, 255, 255, 255 }, factor);
			}
			JsonElement textures = RequireArray(root, "textures");
			if(textureIndex >= textures.GetArrayLength()) {
				throw new InvalidDataException("GLB base-color texture index is invalid.");
			}
			int imageIndex = textures[textureIndex].GetProperty("source").GetInt32();
			JsonElement images = RequireArray(root, "images");
			if(imageIndex < 0 || imageIndex >= images.GetArrayLength() ||
				!images[imageIndex].TryGetProperty("bufferView", out JsonElement imageView)) {
				throw new InvalidDataException("GLB base-color image must be embedded in a bufferView.");
			}
			int viewIndex = imageView.GetInt32();
			if(viewIndex < 0 || viewIndex >= views.Length) {
				throw new InvalidDataException("GLB image references an invalid bufferView.");
			}
			BufferView view = views[viewIndex];
			byte[] encoded = binary.Slice(view.Offset, view.Length).ToArray();
			using SKData data = SKData.CreateCopy(encoded);
			using SKCodec? codec = SKCodec.Create(data);
			if(codec == null || codec.Info.Width <= 0 || codec.Info.Height <= 0 ||
				codec.Info.Width > MaximumSourceTextureSize || codec.Info.Height > MaximumSourceTextureSize) {
				throw new InvalidDataException(
					$"GLB base-color image is invalid or exceeds {MaximumSourceTextureSize}x{MaximumSourceTextureSize}."
				);
			}
			float reduction = Math.Min(
				1.0f,
				Math.Min(
					MaximumTextureSize / (float)codec.Info.Width,
					MaximumTextureSize / (float)codec.Info.Height
				)
			);
			int outputWidth = Math.Max(1, (int)Math.Round(codec.Info.Width * reduction));
			int outputHeight = Math.Max(1, (int)Math.Round(codec.Info.Height * reduction));
			SKImageInfo outputInfo = new(
				outputWidth,
				outputHeight,
				SKColorType.Rgba8888,
				SKAlphaType.Unpremul
			);
			using SKBitmap? source = SKBitmap.Decode(codec);
			if(source == null) {
				throw new InvalidDataException("GLB base-color image could not be decoded safely.");
			}
			using SKBitmap decoded = new(outputInfo);
			if(!source.ScalePixels(decoded, SKFilterQuality.Medium)) {
				throw new InvalidDataException("GLB base-color image could not be resized safely.");
			}
			byte[] rgba = new byte[checked(outputWidth * outputHeight * 4)];
			int packedRowBytes = checked(outputWidth * 4);
			if(decoded.RowBytes == packedRowBytes) {
				Marshal.Copy(decoded.GetPixels(), rgba, 0, rgba.Length);
			} else {
				for(int row = 0; row < outputHeight; row++) {
					Marshal.Copy(
						IntPtr.Add(decoded.GetPixels(), row * decoded.RowBytes),
						rgba,
						row * packedRowBytes,
						packedRowBytes
					);
				}
			}
			return (outputWidth, outputHeight, rgba, factor);
		}

		private static void ApplyBaseColor(byte[] rgba, Vector4 factor)
		{
			for(int index = 0; index < rgba.Length; index += 4) {
				rgba[index] = (byte)Math.Clamp((int)Math.Round(rgba[index] * factor.X), 0, 255);
				rgba[index + 1] = (byte)Math.Clamp((int)Math.Round(rgba[index + 1] * factor.Y), 0, 255);
				rgba[index + 2] = (byte)Math.Clamp((int)Math.Round(rgba[index + 2] * factor.Z), 0, 255);
				rgba[index + 3] = (byte)Math.Clamp((int)Math.Round(rgba[index + 3] * factor.W), 0, 255);
			}
		}

		private static Accessor GetAccessor(Accessor[] accessors, int index)
		{
			if(index < 0 || index >= accessors.Length) {
				throw new InvalidDataException("GLB primitive references an invalid accessor.");
			}
			return accessors[index];
		}

		private static ReadOnlySpan<byte> GetItem(ReadOnlySpan<byte> data, BufferView view, Accessor accessor, int index, int size)
		{
			int stride = view.Stride == 0 ? size : view.Stride;
			int offset = checked(view.Offset + accessor.Offset + index * stride);
			int viewEnd = checked(view.Offset + view.Length);
			if(accessor.Count < 0 || accessor.Offset < 0 || stride < size || offset < view.Offset || offset > viewEnd - size) {
				throw new InvalidDataException("GLB accessor reads outside its bufferView.");
			}
			return data.Slice(offset, size);
		}

		private static float ReadFloat(ReadOnlySpan<byte> data)
		{
			return BitConverter.Int32BitsToSingle(BinaryPrimitives.ReadInt32LittleEndian(data));
		}

		private static JsonElement RequireArray(JsonElement owner, string name)
		{
			if(!owner.TryGetProperty(name, out JsonElement element) || element.ValueKind != JsonValueKind.Array) {
				throw new InvalidDataException($"GLB is missing the '{name}' array.");
			}
			return element;
		}
	}
}
