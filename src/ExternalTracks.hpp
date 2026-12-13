// Adapted from GakuMotion, see include/GakuMotion-LICENSE.txt.
#pragma once

#include <cstdint>
#include <string>
#include <vector>
#include <cmath>
#include <fstream>
#include <filesystem>
#include <algorithm>
#include <cstring>
#include <new>
#include <stdexcept>
#include "StageMath.hpp"


namespace GakuStage::external
{
	// Product-facing file paths use UTF-8; filesystem streams must consume the
	// native path type so non-ASCII track directories do not depend on Windows ACP.
	inline std::filesystem::path MotionPathFromUtf8(const std::string& path)
	{
		return std::filesystem::path(std::u8string(path.begin(), path.end()));
	}

	inline std::string MotionPathToUtf8(const std::filesystem::path& path)
	{
		const auto value = path.u8string();
		return std::string(value.begin(), value.end());
	}

	using Vector3 = KineTexture::Vector3;
    inline bool CameraFinite(Vector3 v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); }
	using Quaternion = KineTexture::Quaternion;
	struct LegacyCameraFrame { Vector3 position, target; float fov{45}; };
	static_assert(sizeof(LegacyCameraFrame) == 28);
	static_assert(sizeof(Vector3) == 12 && sizeof(Quaternion) == 16);

	struct BoneMeta
	{
		uint16_t humanoid_id{0};
		std::string name;
		bool has_position{false};
		bool head_space_eye_delta{false}; // v5 bit1: Head-space eye delta, not an absolute local pose.
	};

	// Locate the clip inside a track directory, in priority order.
	//   motion.gkclip        role-agnostic canonical deltas  (preferred)
	//   motion.gk_world_dump absolute world, recorded truth
	//   motion.gkmotion      legacy world-space file, kept for migration
	// Exactly one file is used per track; see ACTION_FORMATS.md section 0 for why
	// the two roles cannot share one file.
	inline std::string FindMotionFile(const std::string& dir)
	{
		static const char* kCandidates[] = {
			"/motion.gkclip", "/motion.gk_world_dump", "/motion.gkmotion"
		};
		for (const char* c : kCandidates)
		{
			const auto p = MotionPathFromUtf8(dir + c);
			std::ifstream probe(p, std::ios::binary);
			if (probe.is_open()) return MotionPathToUtf8(p);
		}
		return std::string();
	}

	// Gakumas humanoid parent chain, keyed by humanoid id.
	//
	// Source of truth: GAKUMAS_PARENT in tools/vmd2gkmotion/convert.py, cross-checked
	// against the bone table of a real .gkclip. The two MUST stay in sync -- if the
	// writer and this table disagree, a gkclip gets decomposed along one chain while
	// playback accumulates along another, and every bone below the first divergence
	// absorbs its ancestors' error. That is DEFECT 1 in handoff #019.
	//
	// Verified equal to Unity's HumanBodyBones numbering for all 52 emitted bones
	// (including UpperChest = 54), so no translation layer is needed.
	inline int GakumasParentHid(int hid)
	{
		switch (hid)
		{
		case 0: return -1; // Hips, chain root
		case 7: return 0; // Spine        <- Hips
		case 8: return 7; // Chest        <- Spine
		case 54: return 8; // UpperChest   <- Chest
		case 9: return 54; // Neck         <- UpperChest
		case 10: return 9; // Head         <- Neck
		case 21: return 10; // LeftEye      <- Head (neutral Head_Face intermediate)
		case 22: return 10; // RightEye     <- Head
		case 11: return 54; // LeftShoulder <- UpperChest
		case 12: return 54; // RightShoulder<- UpperChest
		case 13: return 11; // LeftUpperArm <- LeftShoulder
		case 14: return 12; // RightUpperArm<- RightShoulder
		case 15: return 13; // LeftLowerArm <- LeftUpperArm
		case 16: return 14; // RightLowerArm<- RightUpperArm
		case 17: return 15; // LeftHand     <- LeftLowerArm
		case 18: return 16; // RightHand    <- RightLowerArm
		case 1: return 0; // LeftUpperLeg <- Hips
		case 2: return 0; // RightUpperLeg<- Hips
		case 3: return 1; // LeftLowerLeg <- LeftUpperLeg
		case 4: return 2; // RightLowerLeg<- RightUpperLeg
		case 5: return 3; // LeftFoot     <- LeftLowerLeg
		case 6: return 4; // RightFoot    <- RightLowerLeg
		case 19: return 5; // LeftToes     <- LeftFoot
		case 20: return 6; // RightToes    <- RightFoot
		// Left hand fingers
		case 24: return 17;
		case 25: return 24;
		case 26: return 25;
		case 27: return 17;
		case 28: return 27;
		case 29: return 28;
		case 30: return 17;
		case 31: return 30;
		case 32: return 31;
		case 33: return 17;
		case 34: return 33;
		case 35: return 34;
		case 36: return 17;
		case 37: return 36;
		case 38: return 37;
		// Right hand fingers
		case 39: return 18;
		case 40: return 39;
		case 41: return 40;
		case 42: return 18;
		case 43: return 42;
		case 44: return 43;
		case 45: return 18;
		case 46: return 45;
		case 47: return 46;
		case 48: return 18;
		case 49: return 48;
		case 50: return 49;
		case 51: return 18;
		case 52: return 51;
		case 53: return 52;
		default: return -1;
		}
	}

	// Build MotionClip::bone_parents from the bone table.
	//
	// Returns, for each bone, the INDEX of its parent within `bones`, or -1 when
	// the parent is absent from the clip -- which makes that bone a chain root,
	// exactly what world_to_canonical_deltas() does for names missing from
	// gk_parents.
	inline std::vector<int> BuildBoneParentIndex(const std::vector<BoneMeta>& bones)
	{
		// At most 256 bones. Avoid attacker-controlled max-HID scratch allocation.
		std::vector<int> parents(bones.size(), -1);
		for (size_t i = 0; i < bones.size(); ++i)
		{
			const int ph = GakumasParentHid(bones[i].humanoid_id);
			if (ph < 0) continue;
			for (size_t j = 0; j < bones.size(); ++j)
				if (bones[j].humanoid_id == ph) { parents[i] = static_cast<int>(j); break; }
		}
		return parents;
	}

	// Build MotionClip::bone_parent_hids -- the SAME chain as BuildBoneParentIndex()
	// but expressed in humanoid ids instead of `bones` indices.
	//
	// WHY BOTH: the two are NOT interchangeable. A gkclip's bone table is emitted in
	// topological order with a GAKUMAS_BONE_ORDER walk, so for 51 of the 52 bones
	// `index != humanoid_id` (only Hips happens to be 0==0). Playback looks parents
	// up in writtenWorldRots[], which is indexed BY HID, so handing it a `bones`
	// index silently reads the wrong bone: Chest (hid 8, index 2) would take
	// LeftUpperLeg (hid 1) as its parent, LeftUpperArm (hid 13, index 8) would take
	// RightFoot (hid 6), and so on for 48 of 51 bones. That is precisely the
	// "arms up, legs twisted, whole body limp" collapse reported on 2026-10-05.
	//
	// Unit tests that use a synthetic hid-contiguous bone table CANNOT catch this,
	// because there index == hid by construction. Always test with a real gkclip.
	inline std::vector<int> BuildBoneParentHids(const std::vector<BoneMeta>& bones)
	{
		std::vector<int> parents(bones.size(), -1);
		for (size_t i = 0; i < bones.size(); ++i)
		{
			parents[i] = GakumasParentHid(bones[i].humanoid_id);
		}
		return parents;
	}

	class MotionClip
	{
	public:
		// Two formats share this container because they differ only in the SPACE
		// the stored quaternions live in, not in their layout:
		//
		//   kGkWorldDump ("GKWDMP")  absolute actor-relative WORLD rotations.
		//                            Recorded ground truth. Portable = no.
		//   kGkClip      ("GKCLIP")   CANONICAL LOCAL DELTAS against a T-pose
		//                            whose local rest is Identity on every bone.
		//                            Contains no character constant, so it is the
		//                            distributable format.
		//
		// See DevAgents/architecture/ACTION_FORMATS.md sections 2 and 3.
		enum class Format : uint8_t
		{
			kGkWorldDump = 0,
			kGkClip = 1,
			kUnknown = 255,
			kLegacyGkmo = 2, // old ".gkmotion", world space, read-only
		};

		Format format{Format::kLegacyGkmo};

		uint32_t version{1};
		float fps{30.0f};
		uint32_t total_frames{0};
		float duration_seconds{0.0f};
		uint32_t bone_count{0};
		float root_scale{0.083f};

		std::vector<BoneMeta> bones;
		// Parent chain for gkclip playback: bone_parents[i] is the INDEX into
		// `bones` of bone i's parent, or -1 when the parent is not in the clip
		// (making that bone a chain root). Parallel to `bones`.
		//
		// Required because a gkclip stores CANONICAL LOCAL deltas: converting one
		// into the world rotation the aux solver and writtenWorldRots[] need means
		// accumulating along the parent chain. Bones are written in topological
		// (parents-first) order, so a single forward pass at playback time
		// suffices -- no per-frame graph walk.
		//
		// Populated by BuildBoneParentIndex() at load time. Never used by the
		// world-space formats, which already store absolute rotations.
		std::vector<int> bone_parents;
		// Same chain as bone_parents, but in humanoid ids. USE THIS for any lookup
		// into a hid-indexed table such as writtenWorldRots[]. bone_parents[] is
		// for indexing `bones` / per-bone arrays (restLocals, boneTransforms) and
		// must never be fed to a hid-indexed table -- see BuildBoneParentHids().
		std::vector<int> bone_parent_hids;
		std::vector<Vector3> root_positions; // size = total_frames
		std::vector<LegacyCameraFrame> camera_frames; // optional existing 7-float tail
		std::vector<Quaternion> bone_rotations; // size = total_frames * bone_count
		// world for world dump / kGkClip local deltas
		// v4 channels use VLActorFaceModel names and normalized [0,1] weights.
		std::vector<std::string> blendshape_names;
		std::vector<float> blendshape_weights; // frame-major

		// True when bone_rotations holds canonical LOCAL deltas and therefore has
		// to be written as aligned local rotations through setLocalRotation.
		// A gkclip must never be written through setWorldRotation: doing so
		// back-subtracts the parent chain, which is a known failure mode.
		bool IsLocalDeltaStream() const { return format == Format::kGkClip; }

		static constexpr size_t kDefaultLoadBudget = 256u * 1024u * 1024u;

		static Format DetectFormat(const char* magic8)
		{
			if (std::memcmp(magic8, "GKCLIPCL", 8) == 0 || std::memcmp(magic8, "GKCLIP\0\0", 8) == 0) return Format::kGkClip;
			if (std::memcmp(magic8, "GKWDMPWD", 8) == 0 || std::memcmp(magic8, "GKWDMP\0\0", 8) == 0) return Format::kGkWorldDump;
			if (std::memcmp(magic8, "GKMO", 4) == 0) return Format::kLegacyGkmo;
			return Format::kUnknown;
		}

		// Parse into a separate candidate. Any rejected input leaves this clip intact.
		bool LoadFromFile(const std::string& filepath, std::string* error = nullptr,
		                  size_t allocationBudget = kDefaultLoadBudget)
		{
			if (error) error->clear();
			try
			{
				MotionClip candidate;
				if (!candidate.ReadValidatedFile(filepath, allocationBudget, error)) return false;
				*this = std::move(candidate);
				return true;
			}
			catch (const std::bad_alloc&)
			{
				if (error) *error = "allocation failed";
				return false;
			}
			catch (const std::length_error&)
			{
				if (error) *error = "allocation length exceeded";
				return false;
			}
		}

	private:
		bool ReadValidatedFile(const std::string& filepath, size_t budget, std::string* error)
		{
			std::ifstream file(MotionPathFromUtf8(filepath), std::ios::binary | std::ios::ate);
			auto fail = [&](const char* reason)
			{
				if (error) *error = std::string(reason) + " at byte " + std::to_string(file.tellg());
				return false;
			};
			if (!file) return fail("cannot open");
			const auto end = file.tellg();
			if (end < 8 || static_cast<uint64_t>(end) > budget) return fail("file size/budget");
			file.seekg(0);
			size_t charged = 0;
			auto charge = [&](size_t count, size_t width)
			{
				if (width && count > (budget - charged) / width) return false;
				charged += count * width;
				return true;
			};
			auto available = [&](size_t count, size_t width)
			{
				const auto position = file.tellg();
				return position >= 0 && position <= end && (!width || count <= static_cast<uint64_t>(end - position) / width);
			};
			auto read = [&](auto& value) { return bool(file.read(reinterpret_cast<char*>(&value), sizeof(value))); };
			char magic[8]{};
			file.read(magic, sizeof(magic));
			format = DetectFormat(magic);
			if (format == Format::kUnknown) return fail("unknown magic/format marker");
			file.seekg(format == Format::kLegacyGkmo ? 4 : 8);
			if (!read(version) || !read(fps) || !read(total_frames) || !read(duration_seconds) ||
				!read(bone_count) || !read(root_scale)) return fail("truncated header");
			if (!std::isfinite(fps) || fps <= 0 || !std::isfinite(duration_seconds) || duration_seconds < 0 ||
				!std::isfinite(root_scale) || root_scale <= 0 || !total_frames || total_frames > 1000000 ||
				!bone_count || bone_count > 256 || version < 1 || version > (format == Format::kGkClip ? 5u : 4u))
				return fail("unsupported header/version");
			if (!charge(bone_count, sizeof(BoneMeta) + 2 * sizeof(int))) return fail("bone allocation budget");
			bones.reserve(bone_count);
			for (uint32_t i = 0; i < bone_count; ++i)
			{
				uint16_t hid{};
				uint8_t nlen{}, hasPos{};
				if (!read(hid) || !read(nlen) || !read(hasPos) || hasPos > (version >= 5 ? 3 : 1) || !nlen ||
					!available(nlen, 1) || !charge(nlen + 1, 1)) return fail("invalid/truncated bone entry");
				const bool eyeDelta = (hasPos & 2) != 0;
				if (eyeDelta && ((hid != 21 && hid != 22) || !(hasPos & 1))) return fail("invalid eye delta flag");
				std::string name(nlen, '\0');
				file.read(name.data(), nlen);
				if (!file || name.find('\0') != std::string::npos) return fail("invalid bone name");
				if (std::any_of(bones.begin(), bones.end(), [&](const BoneMeta& b) { return b.humanoid_id == hid || b.name == name; }))
					return fail("duplicate bone id/name");
				bones.push_back({hid, std::move(name), (hasPos & 1) != 0, eyeDelta});
			}
			bone_parents = BuildBoneParentIndex(bones);
			bone_parent_hids = BuildBoneParentHids(bones);
			for (size_t i = 0; i < bones.size(); ++i)
				if (bones[i].head_space_eye_delta && bone_parents[i] < 0) return fail("eye delta requires Head");
			if (format == Format::kGkClip)
				for (size_t i = 0; i < bone_parents.size(); ++i)
					if (bone_parents[i] >= static_cast<int>(i)) return fail("non-topological legacy bone order");
			const size_t rotations = static_cast<size_t>(total_frames) * bone_count;
			if (!charge(total_frames, sizeof(Vector3)) || !charge(rotations, sizeof(Quaternion)) ||
				!available(total_frames, sizeof(Vector3) + sizeof(Quaternion) * bone_count)) return fail("motion size/budget");
			root_positions.resize(total_frames);
			bone_rotations.resize(rotations);
			for (uint32_t f = 0; f < total_frames; ++f)
			{
				if (!read(root_positions[f]) || !file.read(reinterpret_cast<char*>(&bone_rotations[static_cast<size_t>(f) * bone_count]),
					static_cast<std::streamsize>(sizeof(Quaternion) * bone_count))) return fail("truncated pose");
			}
			for(const auto& p:root_positions) if(!CameraFinite(p)) return fail("invalid root");
            for(const auto& q:bone_rotations) {
                const float dot=Quaternion::Dot(q,q);
                if(!std::isfinite(dot) || std::abs(dot-1.f)>.05f) return fail("invalid rotation");
            }
            if ((format == Format::kGkClip && version >= 4) || file.peek() != std::char_traits<char>::eof())
			{
				uint8_t hasCamera{};
				if (!read(hasCamera) || hasCamera > 1) return fail("camera flag");
				if (hasCamera)
				{
					if (!charge(total_frames, sizeof(LegacyCameraFrame)) || !available(total_frames, sizeof(LegacyCameraFrame))) return fail("camera size/budget");
					camera_frames.resize(total_frames);
					file.read(reinterpret_cast<char*>(camera_frames.data()), static_cast<std::streamsize>(sizeof(LegacyCameraFrame) * total_frames));
					if (!file) return fail("truncated camera");
					for (const auto& c : camera_frames)
						if (!CameraFinite(c.position) || !CameraFinite(c.target) || !std::isfinite(c.fov) || c.fov < 1 || c.fov > 179)
							return fail("invalid camera value");
				}
			}
			if (format == Format::kGkClip && version >= 4)
			{
				uint32_t count{};
				if (!read(count) || count > 1024 || !charge(count, sizeof(std::string))) return fail("morph count/budget");
				blendshape_names.reserve(count);
				for (uint32_t i = 0; i < count; ++i)
				{
					uint16_t length{};
					if (!read(length) || !length || !available(length, 1) || !charge(length + 1, 1)) return fail("morph name size/budget");
					std::string name(length, '\0');
					file.read(name.data(), length);
					if (!file || name.find('\0') != std::string::npos ||
						std::find(blendshape_names.begin(), blendshape_names.end(), name) != blendshape_names.end()) return fail("duplicate/invalid morph name");
					blendshape_names.push_back(std::move(name));
				}
				const size_t weights = static_cast<size_t>(total_frames) * count;
				if (!charge(weights, sizeof(float)) || !available(weights, sizeof(float))) return fail("morph size/budget");
				blendshape_weights.resize(weights);
				if (weights) file.read(reinterpret_cast<char*>(blendshape_weights.data()), static_cast<std::streamsize>(weights * sizeof(float)));
				if (!file || std::any_of(blendshape_weights.begin(), blendshape_weights.end(), [](float w) { return !std::isfinite(w) || w < 0 || w > 1; }))
					return fail("invalid/truncated morph weights");
			}
			if (file.peek() != std::char_traits<char>::eof()) return fail("unexpected trailing payload");
			return true;
		}

	};
struct CameraFrame
	{
		Vector3 position;
		Quaternion rotation;
		float fov{45};
		float orthographicSize{2};
		uint32_t flags{0}; // bit 0: orthographic; bit 1: cut from preceding sample
	};

	static_assert(sizeof(CameraFrame) == 40);

	class CameraTrack
	{
	public:
		float fps{60};
		std::vector<CameraFrame> frames;
		std::string error;

		bool Load(const std::string& path)
		{
			frames.clear();
			error.clear();
			std::ifstream in(MotionPathFromUtf8(path), std::ios::binary | std::ios::ate);
			auto fail = [&](const char* message)
			{
				error = message;
				return false;
			};
			if (!in) return fail("camera file unavailable");
			const auto length = in.tellg();
			in.seekg(0);
			char magic[8]{};
			uint32_t version = 0, count = 0;
			in.read(magic, 8);
			in.read(reinterpret_cast<char*>(&version), 4);
			in.read(reinterpret_cast<char*>(&fps), 4);
			in.read(reinterpret_cast<char*>(&count), 4);
			if (!in || std::memcmp(magic, "GKCAM\0\0\0", 8) != 0 || version != 1)
				return fail("unsupported camera header");
			if (!std::isfinite(fps) || fps <= 0 || fps > 240 || count == 0 || count > 1000000 ||
				length != static_cast<std::streamoff>(20ull + 40ull * count))
				return fail("invalid camera length or sample rate");
			std::vector<CameraFrame> next(count);
			in.read(reinterpret_cast<char*>(next.data()), 40ull * count);
			for (auto& f : next)
			{
				float norm = Quaternion::Dot(f.rotation, f.rotation);
				if (!CameraFinite(f.position) || !std::isfinite(norm) || norm < 1e-8f ||
					!std::isfinite(f.fov) || f.fov < 1 || f.fov > 179 ||
					!std::isfinite(f.orthographicSize) || f.orthographicSize <= 0 || (f.flags & ~3u))
					return fail("invalid camera sample");
				f.rotation = f.rotation.Normalized();
			}
			frames = std::move(next);
			return true;
		}

		bool Sample(float seconds, CameraFrame& out) const
		{
			if (frames.empty() || !std::isfinite(seconds)) return false;
			float frame = std::clamp(seconds * fps, 0.0f, static_cast<float>(frames.size() - 1));
			size_t a = static_cast<size_t>(frame), b = std::min(a + 1, frames.size() - 1);
			float t = frame - static_cast<float>(a);
			out = frames[a];
			if (frames[b].flags & 2u) return true;
			out.position = Vector3::Lerp(out.position, frames[b].position, t);
			out.rotation = Quaternion::Slerp(out.rotation, frames[b].rotation, t);
			out.fov += (frames[b].fov - out.fov) * t;
			out.orthographicSize += (frames[b].orthographicSize - out.orthographicSize) * t;
			return true;
		}
	};

	
    struct PropTravelKey { int frame; Vector3 offset; };
    // Stage-space reconstruction from the Place01 wrist hierarchy and right dummy.
    inline const PropTravelKey meniDogThrow[]{
        {1305, {-1.0979930f, 2.0198055f, 2.2120505f}},
        {1306, {-1.1399750f, 2.3311878f, 2.1753663f}},
        {1307, {-1.1739960f, 2.5614632f, 2.1371433f}},
        {1308, {-1.2020835f, 2.8228038f, 2.1124460f}},
        {1309, {-1.2237872f, 3.0483595f, 2.0987855f}},
        {1310, {-1.2471109f, 3.2408189f, 2.0876739f}},
        {1311, {-1.2683058f, 3.4017155f, 2.0894677f}},
        {1312, {-1.2927578f, 3.5326255f, 2.0997219f}},
        {1313, {-1.3147923f, 3.6547009f, 2.1191218f}},
        {1314, {-1.3362443f, 3.7689651f, 2.1379237f}},
        {1315, {-1.3451806f, 3.8794595f, 2.1567618f}},
        {1316, {-1.3519847f, 3.9835297f, 2.1814152f}},
        {1317, {-1.3642641f, 4.0821390f, 2.2106698f}},
        {1318, {-1.3881452f, 4.1770647f, 2.2310403f}},
        {1319, {-1.3888493f, 4.2700404f, 2.2538436f}},
        {1320, {-1.3892423f, 4.3590602f, 2.2873653f}},
        {1321, {-1.4125975f, 4.4416599f, 2.3035069f}},
        {1322, {-1.4259316f, 4.5208514f, 2.3255800f}},
        {1323, {-1.4434369f, 4.5961528f, 2.3456263f}},
        {1324, {-1.4542698f, 4.6682363f, 2.3616686f}},
        {1325, {-1.4512994f, 4.7376967f, 2.3892649f}},
        {1326, {-1.4556645f, 4.8035525f, 2.4152147f}},
        {1327, {-1.4715226f, 4.8664414f, 2.4319699f}},
        {1328, {-1.4878315f, 4.9253757f, 2.4543285f}},
        {1329, {-1.4881058f, 4.9779035f, 2.4694618f}},
        {1330, {-1.5063325f, 5.0300313f, 2.4864357f}},
        {1331, {-1.5216300f, 5.0806171f, 2.5166807f}},
        {1332, {-1.5309976f, 5.1278360f, 2.5427162f}},
        {1333, {-1.5370620f, 5.1712667f, 2.5624299f}},
        {1334, {-1.5426394f, 5.2113988f, 2.5784808f}},
        {1335, {-1.5534323f, 5.2496536f, 2.5996462f}},
        {1336, {-1.5698355f, 5.2829763f, 2.6120192f}},
        {1337, {-1.5604796f, 5.3139702f, 2.6553088f}},
        {1338, {-1.5618167f, 5.3411958f, 2.6790282f}},
        {1339, {-1.5645977f, 5.3616843f, 2.6830157f}},
        {1340, {-1.5723613f, 5.3843853f, 2.7017285f}},
        {1341, {-1.5842684f, 5.4063072f, 2.7124864f}},
        {1342, {-1.5928875f, 5.4283374f, 2.7269384f}},
        {1343, {-1.5869818f, 5.4437437f, 2.7303281f}},
        {1344, {-1.5830957f, 5.4605424f, 2.7397656f}},
        {1345, {-1.5826685f, 5.4718519f, 2.7418495f}},
        {1346, {-1.5908653f, 5.4831456f, 2.7475031f}},
        {1347, {-1.6095871f, 5.4934646f, 2.7500542f}},
        {1348, {-1.6113366f, 5.4942813f, 2.7534280f}},
        {1349, {-1.6235918f, 5.4968112f, 2.7614687f}},
        {1350, {-1.6185328f, 5.4981416f, 2.7875969f}},
        {1351, {-1.6124394f, 5.4976401f, 2.8115913f}},
        {1352, {-1.6134977f, 5.4937742f, 2.8224329f}},
    };

    struct AmbientKey { int frame; std::array<float, 3> rgb; };

    // BgBL keys sampled from the same data used in the stage material.
    inline constexpr AmbientKey meniAmbient[]{
        {0, {0.99483764f, 0.99483764f, 0.99483764f}},
        {1833, {0.99483764f, 0.99483764f, 0.99483764f}},
        {1834, {0.84622848f, 0.81182504f, 0.99483764f}},
        {1914, {0.84622848f, 0.81182504f, 0.99483764f}},
        {1915, {0.96668184f, 0.87092566f, 0.90926522f}},
        {3038, {0.96668184f, 0.87092566f, 0.90926522f}},
        {3143, {0.29407579f, 0.23719923f, 0.35663992f}},
        {3451, {0.29407579f, 0.23719923f, 0.35663992f}},
        {3452, {0.46035624f, 0.38232982f, 0.54618531f}},
        {3550, {0.46035624f, 0.38232982f, 0.54618531f}},
        {3551, {0.49037430f, 0.38232973f, 0.54618531f}},
        {3561, {0.49037430f, 0.38232973f, 0.54618531f}},
        {3562, {0.38232973f, 0.50860578f, 0.54618531f}},
        {3572, {0.38232973f, 0.50860578f, 0.54618531f}},
        {3573, {0.54618531f, 0.46773008f, 0.38232973f}},
        {3583, {0.54618531f, 0.46773008f, 0.38232973f}},
        {3584, {0.38232973f, 0.54618531f, 0.44060832f}},
        {3595, {0.38232973f, 0.54618531f, 0.44060832f}},
        {3596, {0.49037430f, 0.38232973f, 0.54618531f}},
        {3607, {0.49037430f, 0.38232973f, 0.54618531f}},
        {3608, {0.38232973f, 0.50860578f, 0.54618531f}},
        {3619, {0.38232973f, 0.50860578f, 0.54618531f}},
        {3620, {0.54618531f, 0.46773008f, 0.38232973f}},
        {3630, {0.54618531f, 0.46773008f, 0.38232973f}},
        {3631, {0.38232973f, 0.54618531f, 0.44060832f}},
        {3639, {0.38232973f, 0.54618531f, 0.44060832f}},
        {3648, {0.49037430f, 0.38232973f, 0.54618531f}},
        {3693, {0.49037430f, 0.38232973f, 0.54618531f}},
        {3694, {0.45935631f, 0.38258222f, 0.54434514f}},
        {3840, {0.45935631f, 0.38258222f, 0.54434514f}},
        {3881, {0.91170365f, 0.88690710f, 0.99483764f}},
        {4298, {0.91170365f, 0.88690710f, 0.99483764f}},
        {4299, {0.99483764f, 0.99483764f, 0.99483764f}},
        {4317, {0.41520920f, 0.43524057f, 0.77897668f}},
        {4369, {0.41520920f, 0.43524057f, 0.77897668f}},
        {4370, {0.99483764f, 0.99483764f, 0.99483764f}},
    };

inline const Vector3 origins[] = {
    {0.00000000f, 0, -0.00000000f},
    {1.18966867f, 0, -1.22921533f},
    {0.81918955f, 0, -0.84823435f},
    {0.43596175f, 0, -0.39903582f},
    {4.65593949f, 0, -11.83162973f},
    {1.43309048f, 0, -12.71645430f},
    {1.69295917f, 0, -3.73110569f},
    {5.91687033f, 0, -12.29745342f},
    {3.26204822f, 0, -5.51512129f},
    {4.12084800f, 0, -5.43832146f},
};
    enum class Anchor { Grip, Camera, Stage, Hidden, CameraToStage };
    enum class Movement { Hold, Linear, Smooth, Throw, Handoff, GripThrow, SourceAttachment };

    struct Cue
    {
        int prop{}, place{};
        bool left{};
        int first{}, last{};
        Vector3 position{}, rotation{};
        Anchor anchor{Anchor::Grip};
        Movement movement{Movement::Hold};
        int bone{-1};
        int blendFrames{10};
        Vector3 endPosition{}, endRotation{};
        float arcHeight{0.5f};
        bool hideAfter{};

    };

    // Meni Shuki Rush preset, aligned to the reference video at 30 fps.
    inline const std::vector<Cue> legacyDefaults{
        {1, 1, false, 939, 1353, {}, {0, 180, 0}},
        {2, 8, false, 1095, 1353},
        {5, 3, false, 1060, 1353},
        {6, 8, true, 1095, 1353},
        {7, 2, true, 1038, 1353},
        {8, 7, true, 1100, 1353},
        {10, 4, false, 1353, 1400}, {11, 4, true, 1353, 1400},
        {10, 1, true, 1400, 1690}, {11, 1, false, 1400, 1690},
        {10, 4, false, 1690, 1710}, {11, 4, true, 1690, 1710},
    };

    inline constexpr size_t maxCues = 128;
    inline constexpr int lastFrame = 4806;

    inline Vector3 StageEuler(const Quaternion& q)
    {
        // Invert FromEulerDegreesXYZ (Rx * Ry * Rz).
        const auto right = q.Rotate({1, 0, 0});
        const auto up = q.Rotate({0, 1, 0});
        const auto forward = q.Rotate({0, 0, 1});
        const float cosY = std::hypot(forward.y, forward.z);
        constexpr float degrees = 57.295779513f;
        return {
            degrees * (cosY > 1e-6f ? std::atan2(-forward.y, forward.z) : std::atan2(up.z, up.y)),
            degrees * std::atan2(forward.x, cosY),
            degrees * (cosY > 1e-6f ? std::atan2(-up.x, right.x) : 0.f),
        };
    }

    inline void UpgradeLegacy(std::vector<Cue>& cues)
    {
        // Preserve authored v1 offsets. Convert the stock camera shot only when
        // both of its original clips still have their stock values.
        const auto stock = [&](int place, int first, int last) {
            return std::find_if(cues.begin(), cues.end(), [&](const Cue& c) {
                return c.prop == 11 && c.place == place && c.left == (place == 4) &&
                    c.first == first && c.last == last && c.position.x == 0 && c.position.y == 0 && c.position.z == 0 &&
                    c.rotation.x == 0 && c.rotation.y == 0 && c.rotation.z == 0;
            });
        };
        const auto grip = stock(1, 1400, 1690);
        const auto exit = stock(4, 1690, 1710);
        if (grip != cues.end() && exit != cues.end() && cues.size() < maxCues)
        {
            Cue hold = *grip;
            grip->last = 1484;
            hold.first = 1484;
            hold.anchor = Anchor::Camera;
            hold.position = {-0.42f, -0.45f, 0.86f};
            hold.rotation = {-90.f, 0, 0};
            *exit = hold;
            hold.last = 1665;
            exit->first = hold.last;
            exit->last = 1741;
            exit->anchor = Anchor::CameraToStage;
            exit->hideAfter = true;
            cues.push_back(hold);
        }
        for (auto& cue : cues)
        {
            if (cue.anchor != Anchor::Grip) continue;
            const auto prior = std::find_if(cues.begin(), cues.end(), [&](const Cue& c) {
                return c.prop == cue.prop && c.anchor == Anchor::Grip && c.place != cue.place &&
                    c.last <= cue.first && cue.first - c.last <= 2;
            });
            if (prior != cues.end())
            {
                cue.movement = Movement::Handoff;
                prior->last = cue.first;
            }
        }
    }

    inline const std::vector<Cue> meniDefaults = [] {
        auto cues = legacyDefaults;
        UpgradeLegacy(cues);
        auto& heldDog = cues.front();
        auto launch = heldDog;
        heldDog.last = 1305;
        launch.first = heldDog.last;
        launch.last = 1353;
        launch.movement = Movement::GripThrow;
        launch.hideAfter = true;
        cues.push_back(launch);
        return cues;
    }();

}
