#include "Engine/Core/DebugUiWorkspace.h"
#include "GpuParticleEffectData.h"
#include "GpuParticleEditor.h"

#include "GpuParticleEffectSerializer.h"
#include "GpuParticleRenderer.h"
#include "GpuParticleResources.h"
#include "GpuParticleTypes.h"

#ifdef USE_IMGUI
#include "externals/imgui/imgui.h"
#endif

#include <algorithm>
#include <cstring>
#include <cstdio>
#include <string>
#include <vector>

namespace ReepEngine {

namespace {

template<typename TValue>
void ClampSelection(int& selection, const std::vector<TValue>& values) {
	selection = values.empty() ? -1 : std::clamp(selection, 0, static_cast<int>(values.size() - 1));
}

struct ParticleTypeEditResult {
	bool changed = false;
	bool textureChanged = false;
};

const char* ToBlendName(D3D12_BLEND blend) {
	switch (blend) {
	case D3D12_BLEND_ZERO:
		return "ZERO";
	case D3D12_BLEND_ONE:
		return "ONE";
	case D3D12_BLEND_SRC_ALPHA:
		return "SRC_ALPHA";
	case D3D12_BLEND_INV_SRC_ALPHA:
		return "INV_SRC_ALPHA";
	default:
		return "Other";
	}
}

const char* ToEmitterShapeLabel(gpuParticle::EmitterShape shape) {
	switch (gpuParticle::ClampEmitterShape(shape)) {
	case gpuParticle::EmitterShape::kBox:
		return "Box";
	case gpuParticle::EmitterShape::kCone:
		return "Cone";
	case gpuParticle::EmitterShape::kSphere:
	default:
		return "Sphere";
	}
}

gpuParticle::ParticleType MakeResetParticleType(size_t index, const std::string& currentName) {
	gpuParticle::State defaultState;
	gpuParticle::EnsureDefaultParticleTypes(defaultState);
	gpuParticle::ParticleType value = gpuParticle::GetParticleType(defaultState, static_cast<uint32_t>(index));
	value.name = currentName.empty() ? "Particle Type " + std::to_string(index) : currentName;
	return value;
}

void RequestPreviewRefresh(gpuParticle::State& state) {
	if (state.useFreeListEmit) {
		gpuParticle::ResetListsForFreeListMode(state);
		gpuParticle::RequestInitialize(state);
		gpuParticle::RequestEmit(state);
		return;
	}
	gpuParticle::RequestInitialize(state);
}

std::string GetEffectPathOrDefault(char* pathBuffer, size_t pathBufferSize) {
	if (pathBuffer[0] == '\0') {
		strncpy_s(pathBuffer, pathBufferSize, gpuParticle::GpuParticleEffectSerializer::kDefaultPath, _TRUNCATE);
	}
	return pathBuffer;
}

void DrawEmitterList(const gpuParticle::State& state, int& selectedEmitterIndex) {
#ifdef USE_IMGUI
	ImGui::BeginChild("EmitterList", ImVec2(0.0f, 116.0f), ImGuiChildFlags_Borders);
	for (size_t emitterIndex = 0; emitterIndex < state.emitters.size(); ++emitterIndex) {
		const gpuParticle::Emitter& emitter = state.emitters[emitterIndex];
		char label[96]{};
		snprintf(
			label,
			sizeof(label),
			"%zu: %s  %s  Count %u  Type %u",
			emitterIndex,
			emitter.enabled ? "Enabled" : "Disabled",
			ToEmitterShapeLabel(emitter.shape),
			emitter.emitCount,
			emitter.particleTypeIndex);
		if (ImGui::Selectable(label, selectedEmitterIndex == static_cast<int>(emitterIndex))) {
			selectedEmitterIndex = static_cast<int>(emitterIndex);
		}
	}
	ImGui::EndChild();
#else
	(void)state;
	(void)selectedEmitterIndex;
#endif
}

bool DrawEmitterInspector(gpuParticle::State& state, int selectedEmitterIndex) {
#ifdef USE_IMGUI
	if (selectedEmitterIndex < 0 || selectedEmitterIndex >= static_cast<int>(state.emitters.size())) {
		ImGui::TextUnformatted("編集するエミッターを選択してください。");
		return false;
	}

	gpuParticle::Emitter& emitter = state.emitters[selectedEmitterIndex];
	bool changed = false;
	ImGui::Text("選択中エミッター (Selected Emitter): %d", selectedEmitterIndex);
	changed |= ImGui::Checkbox("エミッター有効 (Enabled)", &emitter.enabled);
	changed |= ImGui::DragFloat3("発生位置 (Position)", &emitter.position.x, 0.05f, -10.0f, 10.0f, "%.2f");
	changed |= ImGui::DragFloat3("発生方向 (Direction)", &emitter.direction.x, 0.01f, -1.0f, 1.0f, "%.2f");
	changed |= ImGui::DragFloat("発生半径 (Radius)", &emitter.radius, 0.01f, 0.0f, 5.0f, "%.2f");
	const char* shapeItems[] = {
		"Sphere",
		"Box",
		"Cone",
	};
	int shapeIndex = static_cast<int>(gpuParticle::ClampEmitterShape(emitter.shape));
	if (ImGui::Combo("発生形状 (Emitter Shape)", &shapeIndex, shapeItems, IM_ARRAYSIZE(shapeItems))) {
		emitter.shape = static_cast<gpuParticle::EmitterShape>(std::clamp(shapeIndex, 0, static_cast<int>(gpuParticle::kEmitterShapeCount - 1)));
		changed = true;
	}
	if (emitter.shape == gpuParticle::EmitterShape::kBox) {
		changed |= ImGui::DragFloat3("箱サイズ (Box Size)", &emitter.boxSize.x, 0.01f, 0.0f, 10.0f, "%.2f");
	} else if (emitter.shape == gpuParticle::EmitterShape::kCone) {
		changed |= ImGui::DragFloat("円錐高さ (Cone Height)", &emitter.coneHeight, 0.01f, 0.001f, 10.0f, "%.2f");
	}
	int emitCount = static_cast<int>(emitter.emitCount);
	if (ImGui::DragInt("発生数 (Emit Count)", &emitCount, 1.0f, 0, static_cast<int>(gpuParticle::kParticleCount))) {
		emitter.emitCount = static_cast<uint32_t>(std::clamp(emitCount, 0, static_cast<int>(gpuParticle::kParticleCount)));
		changed = true;
	}
	if (ImGui::DragFloat("発生間隔 (Emit Interval)", &emitter.emitInterval, 0.01f, 0.0f, 10.0f, "%.2f sec")) {
		emitter.emitInterval = (std::max)(0.0f, emitter.emitInterval);
		emitter.emitTimer = 0.0f;
		changed = true;
	}
	if (ImGui::DragFloat("発生レート (Emission Rate)", &emitter.emissionRate, 0.1f, 0.0f, 5000.0f, "%.1f / sec")) {
		emitter.emissionRate = (std::max)(emitter.emissionRate, 0.0f);
		emitter.emissionAccumulator = 0.0f;
		changed = true;
	}
	changed |= ImGui::InputScalar("乱数シード (Random Seed)", ImGuiDataType_U32, &emitter.randomSeed);
	const gpuParticle::ParticleType& selectedType = gpuParticle::GetParticleType(state, emitter.particleTypeIndex);
	const char* typeName = selectedType.name.empty() ? "Unnamed" : selectedType.name.c_str();
	if (ImGui::BeginCombo("パーティクル種類 (Particle Type)", typeName)) {
		for (size_t particleTypeIndex = 0; particleTypeIndex < state.particleTypes.size(); ++particleTypeIndex) {
			const gpuParticle::ParticleType& type = state.particleTypes[particleTypeIndex];
			const bool isSelected = emitter.particleTypeIndex == particleTypeIndex;
			const char* itemName = type.name.empty() ? "Unnamed" : type.name.c_str();
			if (ImGui::Selectable(itemName, isSelected)) {
				emitter.particleTypeIndex = static_cast<uint32_t>(particleTypeIndex);
				changed = true;
			}
			if (isSelected) {
				ImGui::SetItemDefaultFocus();
			}
		}
		ImGui::EndCombo();
	}
	ImGui::Text("発生タイマー (Emit Timer): %.2f / %.2f", emitter.emitTimer, emitter.emitInterval);
	ImGui::Text("発生レート蓄積 (Emission Accumulator): %.3f", emitter.emissionAccumulator);
	ImGui::Text("発生待ち数 (Pending Emit Count): %u", emitter.pendingEmitCount);
	ImGui::Text("発生待ち (Pending Emit): %s", emitter.pendingEmit ? "true" : "false");
	emitter.shape = gpuParticle::ClampEmitterShape(emitter.shape);
	emitter.boxSize.x = (std::max)(emitter.boxSize.x, 0.0f);
	emitter.boxSize.y = (std::max)(emitter.boxSize.y, 0.0f);
	emitter.boxSize.z = (std::max)(emitter.boxSize.z, 0.0f);
	emitter.coneHeight = (std::max)(emitter.coneHeight, 0.001f);
	emitter.emissionRate = (std::max)(emitter.emissionRate, 0.0f);
	return changed;
#else
	(void)state;
	(void)selectedEmitterIndex;
	return false;
#endif
}

void DrawParticleTypeList(const gpuParticle::State& state, int& selectedParticleTypeIndex) {
#ifdef USE_IMGUI
	ImGui::BeginChild("ParticleTypeList", ImVec2(0.0f, 116.0f), ImGuiChildFlags_Borders);
	for (size_t particleTypeIndex = 0; particleTypeIndex < state.particleTypes.size(); ++particleTypeIndex) {
		const gpuParticle::ParticleType& type = state.particleTypes[particleTypeIndex];
		char label[96]{};
		snprintf(label, sizeof(label), "%zu: %s%s", particleTypeIndex, type.name.empty() ? "Unnamed" : type.name.c_str(), type.useAtlas ? "  [Atlas]" : "");
		if (ImGui::Selectable(label, selectedParticleTypeIndex == static_cast<int>(particleTypeIndex))) {
			selectedParticleTypeIndex = static_cast<int>(particleTypeIndex);
		}
	}
	ImGui::EndChild();
#else
	(void)state;
	(void)selectedParticleTypeIndex;
#endif
}

ParticleTypeEditResult DrawParticleTypeInspector(gpuParticle::State& state, int selectedParticleTypeIndex, const GpuParticleRenderer& renderer) {
#ifdef USE_IMGUI
	if (selectedParticleTypeIndex < 0 || selectedParticleTypeIndex >= static_cast<int>(state.particleTypes.size())) {
		ImGui::TextUnformatted("編集するパーティクル種類を選択してください。");
		return {};
	}

	gpuParticle::ParticleType& type = state.particleTypes[selectedParticleTypeIndex];
	ParticleTypeEditResult result;
	ImGui::Text("選択中種類 (Selected ParticleType): %d", selectedParticleTypeIndex);
	char nameBuffer[64]{};
	snprintf(nameBuffer, sizeof(nameBuffer), "%s", type.name.c_str());
	if (ImGui::InputText("名前 (Name)", nameBuffer, sizeof(nameBuffer))) {
		type.name = nameBuffer;
		result.changed = true;
	}
	char texturePathBuffer[260]{};
	snprintf(texturePathBuffer, sizeof(texturePathBuffer), "%s", type.texturePath.c_str());
	if (ImGui::InputText("テクスチャパス (Texture Path)", texturePathBuffer, sizeof(texturePathBuffer))) {
		type.texturePath = texturePathBuffer;
		result.changed = true;
		result.textureChanged = true;
	}
	result.changed |= ImGui::Checkbox("テクスチャの色を使う (Use Texture Color)", &type.useTextureColor);
	if (ImGui::Button("テクスチャ再読込 (Reload Texture)")) {
		result.textureChanged = true;
	}
	ImGui::Text("テクスチャ番号 (Texture Index): %d", type.textureIndex);
	ImGui::Text("フォールバック使用中 (Using Fallback): %s", renderer.IsUsingFallbackTexture(type) ? "true" : "false");
	result.changed |= ImGui::ColorEdit4("基本色 (Base Color)", &type.baseColor.x);
	result.changed |= ImGui::ColorEdit4("開始色 (Start Color)", &type.startColor.x);
	result.changed |= ImGui::ColorEdit4("終了色 (End Color)", &type.endColor.x);
	result.changed |= ImGui::DragFloat("開始サイズ (Start Scale)", &type.startScale, 0.005f, 0.001f, 1.0f, "%.3f");
	result.changed |= ImGui::DragFloat("終了サイズ (End Scale)", &type.endScale, 0.005f, 0.001f, 1.0f, "%.3f");
	result.changed |= ImGui::DragFloat("寿命 最小 (LifeTime Min)", &type.lifeTimeMin, 0.01f, 0.01f, 30.0f, "%.2f sec");
	result.changed |= ImGui::DragFloat("寿命 最大 (LifeTime Max)", &type.lifeTimeMax, 0.01f, 0.01f, 30.0f, "%.2f sec");
	result.changed |= ImGui::DragFloat("速度 最小 (Speed Min)", &type.speedMin, 0.01f, 0.0f, 20.0f, "%.2f");
	result.changed |= ImGui::DragFloat("速度 最大 (Speed Max)", &type.speedMax, 0.01f, 0.0f, 20.0f, "%.2f");
	result.changed |= ImGui::DragFloat("重力 (Gravity)", &type.gravity, 0.01f, -20.0f, 20.0f, "%.2f");
	result.changed |= ImGui::DragFloat("空気抵抗 (Drag)", &type.drag, 0.01f, 0.0f, 10.0f, "%.2f");
	if (ImGui::TreeNodeEx("簡易物理設定 (Particle Physics)", ImGuiTreeNodeFlags_DefaultOpen)) {
		ImGui::TextUnformatted("平面に当たった粒子を跳ね返し、横方向速度に摩擦をかけます。");
		result.changed |= ImGui::Checkbox("物理演算を使う (Enable Physics)", &type.enablePhysics);
		result.changed |= ImGui::Checkbox("平面衝突を使う (Enable Plane Collision)", &type.enablePlaneCollision);
		result.changed |= ImGui::DragFloat("衝突平面Y (Collision Plane Y)", &type.collisionPlaneY, 0.01f, -100.0f, 100.0f, "%.2f");
		result.changed |= ImGui::DragFloat("跳ね返り係数 (Restitution)", &type.restitution, 0.01f, 0.0f, 1.0f, "%.2f");
		result.changed |= ImGui::DragFloat("摩擦 (Friction)", &type.friction, 0.01f, 0.0f, 1.0f, "%.2f");
		result.changed |= ImGui::DragFloat("停止しきい値 (Bounce Velocity Threshold)", &type.bounceVelocityThreshold, 0.01f, 0.0f, 10.0f, "%.2f");
		int maxBounceCount = static_cast<int>(type.maxBounceCount);
		if (ImGui::DragInt("最大跳ね返り回数 (Max Bounce Count)", &maxBounceCount, 0.05f, 0, 255)) {
			type.maxBounceCount = static_cast<uint32_t>(std::clamp(maxBounceCount, 0, 255));
			result.changed = true;
		}
		result.changed |= ImGui::Checkbox("平面下で消す (Kill Below Plane)", &type.killBelowPlane);
		result.changed |= ImGui::DragFloat("衝突減衰 (Collision Damping)", &type.collisionDamping, 0.01f, 0.0f, 2.0f, "%.2f");
		ImGui::TreePop();
	}
	if (ImGui::TreeNodeEx("風圧フィールド反応 (Influence Field Response)", ImGuiTreeNodeFlags_DefaultOpen)) {
		ImGui::TextWrapped("Player/Enemy周囲の風圧でParticleを押しのけます。火花はON、煙などは倍率を下げると自然です。");
		result.changed |= ImGui::Checkbox("風圧を受ける (Affected By Influence Field)", &type.affectedByInfluenceField);
		result.changed |= ImGui::DragFloat("風圧反応倍率 (Influence Response Scale)", &type.influenceResponseScale, 0.01f, 0.0f, 10.0f, "%.2f");
		ImGui::TreePop();
	}
	if (ImGui::TreeNodeEx("レール相対流れ (Rail Particle Flow)", ImGuiTreeNodeFlags_DefaultOpen)) {
		ImGui::TextWrapped("Rail Shooter用の相対流れを受けるParticleだけONにします。velocityへ蓄積せず、最終移動にだけ足されます。");
		result.changed |= ImGui::Checkbox("レール流れを受ける (Affected By Rail Flow)", &type.affectedByRailFlow);
		result.changed |= ImGui::DragFloat("レール流れ倍率 (Rail Flow Scale)", &type.railFlowScale, 0.01f, 0.0f, 10.0f, "%.2f");
		ImGui::TreePop();
	}
	if (ImGui::TreeNodeEx("チャージ収束 (Charge Gather)", ImGuiTreeNodeFlags_DefaultOpen)) {
		ImGui::TextWrapped("Playerショット溜め中に、ParticleをPlayer前方のチャージ核へ吸い寄せます。既存EffectではOFFのままです。");
		result.changed |= ImGui::Checkbox("チャージ収束を受ける (Affected By Charge Gather)", &type.affectedByChargeGather);
		int targetMode = static_cast<int>(type.chargeGatherTargetMode);
		if (ImGui::Combo("収束ターゲット (Target Mode)", &targetMode, "World Target\0Player Front Core\0Reserved 2\0Reserved 3\0")) {
			type.chargeGatherTargetMode = static_cast<uint32_t>(std::clamp(targetMode, 0, 3));
			result.changed = true;
		}
		result.changed |= ImGui::DragFloat3("ターゲット補正 (Target Offset)", &type.chargeGatherTargetOffset.x, 0.01f, -10.0f, 10.0f, "%.2f");
		result.changed |= ImGui::DragFloat("収束力 (Gather Strength)", &type.chargeGatherStrength, 0.01f, 0.0f, 100.0f, "%.2f");
		result.changed |= ImGui::DragFloat("吸収半径 (Kill Radius)", &type.chargeGatherKillRadius, 0.005f, 0.001f, 10.0f, "%.3f");
		result.changed |= ImGui::DragFloat("渦巻き力 (Swirl Strength)", &type.chargeGatherSwirlStrength, 0.01f, 0.0f, 100.0f, "%.2f");
		result.changed |= ImGui::DragFloat("反応倍率 (Response Scale)", &type.chargeGatherResponseScale, 0.01f, 0.0f, 10.0f, "%.2f");
		result.changed |= ImGui::Checkbox("チャージ率でサイズ変化 (Scale By Charge Rate)", &type.scaleByChargeRate);
		result.changed |= ImGui::Checkbox("チャージ率で明るさ変化 (Brightness By Charge Rate)", &type.brightnessByChargeRate);
		result.changed |= ImGui::Checkbox("チャージ率で発生量変化 (Emission By Charge Rate)", &type.emissionByChargeRate);
		ImGui::TreePop();
	}
	result.changed |= ImGui::Checkbox("アトラス使用 (Use Atlas)", &type.useAtlas);
	int atlasRows = static_cast<int>(type.atlasRows);
	if (ImGui::DragInt("アトラス行数 (Atlas Rows)", &atlasRows, 0.05f, 1, 64)) {
		type.atlasRows = static_cast<uint32_t>(std::clamp(atlasRows, 1, 64));
		result.changed = true;
	}
	int atlasColumns = static_cast<int>(type.atlasColumns);
	if (ImGui::DragInt("アトラス列数 (Atlas Columns)", &atlasColumns, 0.05f, 1, 64)) {
		type.atlasColumns = static_cast<uint32_t>(std::clamp(atlasColumns, 1, 64));
		result.changed = true;
	}
	int frameCount = static_cast<int>(type.frameCount);
	if (ImGui::DragInt("コマ数 (Atlas Frame Count)", &frameCount, 0.05f, 1, 4096)) {
		type.frameCount = static_cast<uint32_t>(std::clamp(frameCount, 1, 4096));
		result.changed = true;
	}
	result.changed |= ImGui::DragFloat("コマ速度 (Frame Speed)", &type.frameSpeed, 0.05f, 0.0f, 120.0f, "%.2f fps");
	result.changed |= ImGui::Checkbox("ループ再生 (Loop Atlas)", &type.loopAtlas);
	gpuParticle::ClampParticleMotion(type);
	gpuParticle::ClampParticleChargeGather(type);
	type.atlasRows = (std::max)(type.atlasRows, 1u);
	type.atlasColumns = (std::max)(type.atlasColumns, 1u);
	gpuParticle::ClampParticleAtlasFrames(type);
	ImGui::Text("アトラス最大コマ数 (Atlas Capacity): %u", type.atlasRows * type.atlasColumns);
	return result;
#else
	(void)state;
	(void)selectedParticleTypeIndex;
	(void)renderer;
	return {};
#endif
}

}

GpuParticleEditor::GpuParticleEditor() {
	strncpy_s(effectPath_, sizeof(effectPath_), gpuParticle::GpuParticleEffectSerializer::kDefaultPath, _TRUNCATE);
	gpuParticle::State defaultState;
	gpuParticle::EnsureDefaultParticleTypes(defaultState);
	gpuParticle::EnsureDefaultEmitter(defaultState);
	editingEffectData_ = gpuParticle::CreateParticleEffectDataFromState(defaultState);
}

void GpuParticleEditor::SyncEditingEffectDataFromState(const gpuParticle::State& state) {
	editingEffectData_ = gpuParticle::CreateParticleEffectDataFromState(state);
}

void GpuParticleEditor::ApplyEditingEffectDataToState(gpuParticle::State& state, GpuParticleResources& resources, GpuParticleRenderer& renderer) {
	gpuParticle::ApplyParticleEffectDataToState(editingEffectData_, state);
	renderer.ReloadParticleTypeTextures(state);
	resources.UploadParticleTypes(state);
}

void GpuParticleEditor::DrawImGui(gpuParticle::State& state, GpuParticleResources& resources, GpuParticleRenderer& renderer, uint32_t particleTextureIndex) {
#ifdef USE_IMGUI
	gpuParticle::EnsureDefaultParticleTypes(state);
	gpuParticle::EnsureDefaultEmitter(state);
	renderer.RefreshParticleTypeTextures(state);
	ClampSelection(selectedEmitterIndex_, state.emitters);
	ClampSelection(selectedParticleTypeIndex_, state.particleTypes);

	if (debugUiWorkspace::BeginPanel("GPUパーティクルエディタ (GPU Particle Editor)")) {
		bool needsPreviewRefresh = false;
		bool particleTypesChanged = false;

		ImGui::SeparatorText("プレビュー (Preview)");
		ImGui::Checkbox("GPUパーティクル表示 (Show GPU Particle)", &state.isEnabled);
		ImGui::Text("生存数 推定 (Alive Count Approx): %u", state.activeCountEstimate);
		ImGui::Text("エミッター数 (Emitter Count): %zu", state.emitters.size());
		ImGui::Text("パーティクル種類数 (ParticleType Count): %zu / %u", state.particleTypes.size(), gpuParticle::kMaxParticleTypes);

		ImGui::SeparatorText("描画診断 (Render Diagnostics)");
		const char* debugViewItems[] = {
			"Normal",
			"Solid Color No Texture",
			"Show Texture Alpha",
			"Show Texture RGB",
			"Show Final Alpha",
			"Force Magenta",
			"Force Discard All",
			"Show Particle Color",
			"Show Texture Alpha Transparent",
			"Procedural Circle Mask",
		};
		int debugViewMode = static_cast<int>(state.particleDebugViewMode);
		if (ImGui::Combo("PS表示モード (PS Debug View)", &debugViewMode, debugViewItems, IM_ARRAYSIZE(debugViewItems))) {
			state.particleDebugViewMode = static_cast<uint32_t>(std::clamp(debugViewMode, 0, IM_ARRAYSIZE(debugViewItems) - 1));
		}
		ImGui::Text("BlendEnable: %s", renderer.IsParticleBlendEnabled() ? "true" : "false");
		ImGui::Text("Color Blend: Src=%s Dest=%s", ToBlendName(renderer.GetParticleSrcBlend()), ToBlendName(renderer.GetParticleDestBlend()));
		ImGui::Text("Alpha Blend: Src=%s Dest=%s", ToBlendName(renderer.GetParticleSrcBlendAlpha()), ToBlendName(renderer.GetParticleDestBlendAlpha()));
		if (selectedParticleTypeIndex_ >= 0 && selectedParticleTypeIndex_ < static_cast<int>(state.particleTypes.size())) {
			const gpuParticle::ParticleType& selectedType = state.particleTypes[selectedParticleTypeIndex_];
			ImGui::Text("選択Type TextureIndex: %d", selectedType.textureIndex);
			ImGui::TextWrapped("選択Type TexturePath: %s", selectedType.texturePath.empty() ? "(fallback circle2.png)" : selectedType.texturePath.c_str());
			ImGui::Text("選択Type Fallback: %s", renderer.IsUsingFallbackTexture(selectedType) ? "true" : "false");
			ImGui::Text("選択Type BaseColor RGBA: %.3f, %.3f, %.3f, %.3f",
				selectedType.baseColor.x, selectedType.baseColor.y, selectedType.baseColor.z, selectedType.baseColor.w);
			ImGui::Text("選択Type StartColor RGBA: %.3f, %.3f, %.3f, %.3f",
				selectedType.startColor.x, selectedType.startColor.y, selectedType.startColor.z, selectedType.startColor.w);
			ImGui::Text("選択Type EndColor RGBA: %.3f, %.3f, %.3f, %.3f",
				selectedType.endColor.x, selectedType.endColor.y, selectedType.endColor.z, selectedType.endColor.w);
			ImGui::Text("選択Type Drag: %.3f", selectedType.drag);
			ImGui::TextUnformatted("Normal color は VS で StartColor から EndColor へ寿命補間されます。");
		}
		if (selectedEmitterIndex_ >= 0 && selectedEmitterIndex_ < static_cast<int>(state.emitters.size())) {
			const gpuParticle::Emitter& selectedEmitter = state.emitters[selectedEmitterIndex_];
			const gpuParticle::ParticleType& emitterType = gpuParticle::GetParticleType(state, selectedEmitter.particleTypeIndex);
			ImGui::Text("選択Emitter ParticleTypeIndex: %u", selectedEmitter.particleTypeIndex);
			ImGui::Text("選択Emitter Sample TextureIndex: %d", emitterType.textureIndex);
			ImGui::TextWrapped("選択Emitter Sample TexturePath: %s", emitterType.texturePath.empty() ? "(fallback circle2.png)" : emitterType.texturePath.c_str());
			ImGui::Text("選択Emitter Fallback: %s", renderer.IsUsingFallbackTexture(emitterType) ? "true" : "false");
		}

		ImGui::SeparatorText("実行状態 (Runtime)");
		ImGui::Checkbox("更新CS有効 (Update Particle CS)", &state.isUpdateEnabled);
		ImGui::DragFloat("経過時間 (Delta Time)", &state.deltaTime, 0.001f, 0.0f, gpuParticle::kMaxSimulationStepSeconds, "%.4f");
		ImGui::Checkbox("乱数初期化 (Random Initialize)", &state.isRandomInitializeEnabled);
		ImGui::Checkbox("エミッターシステム有効 (Emitter System)", &state.isEmitterEnabled);
		if (ImGui::Checkbox("未使用リスト発生 (Use FreeList Emit)", &state.useFreeListEmit)) {
			gpuParticle::ResetListsForFreeListMode(state);
			gpuParticle::RequestInitialize(state);
			if (state.useFreeListEmit) {
				gpuParticle::RequestEmit(state);
			}
		}
		if (ImGui::Checkbox("死亡リスト使用 (Use DeadList)", &state.useDeadList)) {
			gpuParticle::ResetListsForFreeListMode(state);
			if (state.useFreeListEmit) {
				gpuParticle::RequestInitialize(state);
				gpuParticle::RequestEmit(state);
			}
		}
		ImGui::Checkbox("死亡リスト自動再利用 (Auto Recycle DeadList)", &state.autoRecycleDeadList);
		int recycleCount = static_cast<int>(state.recycleCount);
		if (ImGui::DragInt("再利用数 (Recycle Count)", &recycleCount, 1.0f, 0, static_cast<int>(gpuParticle::kParticleCount))) {
			state.recycleCount = static_cast<uint32_t>(std::clamp(recycleCount, 0, static_cast<int>(gpuParticle::kParticleCount)));
		}
		if (ImGui::Button("死亡リストを未使用リストへ再利用 (Recycle)")) {
			gpuParticle::RequestRecycle(state);
		}
		ImGui::Text("前回再利用Dispatch数 (Last Recycle Dispatch Count): %u", state.lastRecycleDispatchCount);

		ImGui::SeparatorText("エフェクトJSON (Effect JSON)");
		ImGui::InputText("保存/読込パス (Effect Path)", effectPath_, sizeof(effectPath_));
		if (ImGui::Button("エフェクト保存 (Save Effect)")) {
			const std::string path = GetEffectPathOrDefault(effectPath_, sizeof(effectPath_));
			SyncEditingEffectDataFromState(state);
			if (gpuParticle::GpuParticleEffectSerializer::Save(editingEffectData_, path)) {
				effectIoStatus_ = "Saved effect JSON: " + path;
			} else {
				effectIoStatus_ = "Save failed: could not write effect JSON.";
			}
		}
		ImGui::SameLine();
		if (ImGui::Button("エフェクト読込 (Load Effect)")) {
			const std::string path = GetEffectPathOrDefault(effectPath_, sizeof(effectPath_));
			if (gpuParticle::GpuParticleEffectSerializer::Load(path, editingEffectData_)) {
				ApplyEditingEffectDataToState(state, resources, renderer);
				gpuParticle::ClampEmitterParticleTypeIndices(state);
				ClampSelection(selectedEmitterIndex_, state.emitters);
				ClampSelection(selectedParticleTypeIndex_, state.particleTypes);
				effectIoStatus_ = "Loaded effect JSON: " + path;
			} else {
				effectIoStatus_ = "Load failed: could not parse effect JSON.";
			}
		}
		if (!effectIoStatus_.empty()) {
			ImGui::TextWrapped("JSON状態 (JSON Status): %s", effectIoStatus_.c_str());
		}

		ImGui::SeparatorText("パーティクル種類 (Particle Types)");
		ImGui::BeginDisabled(state.particleTypes.size() >= gpuParticle::kMaxParticleTypes);
		if (ImGui::Button("パーティクル種類を追加 (Add)")) {
			gpuParticle::ParticleType type = MakeResetParticleType(state.particleTypes.size(), "Particle Type " + std::to_string(state.particleTypes.size()));
			state.particleTypes.push_back(type);
			selectedParticleTypeIndex_ = static_cast<int>(state.particleTypes.size() - 1);
			particleTypesChanged = true;
		}
		ImGui::EndDisabled();
		ImGui::SameLine();
		ImGui::BeginDisabled(selectedParticleTypeIndex_ < 0 || state.particleTypes.size() >= gpuParticle::kMaxParticleTypes);
		if (ImGui::Button("複製 (Duplicate)##ParticleType")) {
			gpuParticle::ParticleType copy = state.particleTypes[selectedParticleTypeIndex_];
			copy.name += " Copy";
			state.particleTypes.push_back(copy);
			selectedParticleTypeIndex_ = static_cast<int>(state.particleTypes.size() - 1);
			particleTypesChanged = true;
		}
		ImGui::EndDisabled();
		ImGui::SameLine();
		ImGui::BeginDisabled(selectedParticleTypeIndex_ < 0);
		if (ImGui::Button("初期化 (Reset)##ParticleType")) {
			const std::string name = state.particleTypes[selectedParticleTypeIndex_].name;
			state.particleTypes[selectedParticleTypeIndex_] = MakeResetParticleType(static_cast<size_t>(selectedParticleTypeIndex_), name);
			particleTypesChanged = true;
		}
		ImGui::EndDisabled();
		ImGui::SameLine();
		ImGui::BeginDisabled(state.particleTypes.size() <= 1 || selectedParticleTypeIndex_ < 0);
		if (ImGui::Button("削除 (Remove)##ParticleType")) {
			state.particleTypes.erase(state.particleTypes.begin() + selectedParticleTypeIndex_);
			gpuParticle::EnsureDefaultParticleTypes(state);
			ClampSelection(selectedParticleTypeIndex_, state.particleTypes);
			gpuParticle::ClampEmitterParticleTypeIndices(state);
			particleTypesChanged = true;
			needsPreviewRefresh |= !state.useFreeListEmit;
		}
		ImGui::EndDisabled();
		DrawParticleTypeList(state, selectedParticleTypeIndex_);
		ImGui::SeparatorText("種類詳細 (ParticleType Inspector)");
		const ParticleTypeEditResult particleTypeEditResult = DrawParticleTypeInspector(state, selectedParticleTypeIndex_, renderer);
		particleTypesChanged |= particleTypeEditResult.changed;
		if (particleTypeEditResult.textureChanged) {
			renderer.ReloadParticleTypeTextures(state);
			resources.UploadParticleTypes(state);
		}

		ImGui::SeparatorText("エミッター (Emitters)");
		if (ImGui::Button("エミッターを追加 (Add)")) {
			gpuParticle::Emitter emitter;
			emitter.position.x = static_cast<float>(state.emitters.size()) * 1.5f;
			emitter.randomSeed = static_cast<uint32_t>(state.emitters.size()) + 1u;
			emitter.particleTypeIndex = static_cast<uint32_t>(state.emitters.size() % state.particleTypes.size());
			state.emitters.push_back(emitter);
			selectedEmitterIndex_ = static_cast<int>(state.emitters.size() - 1);
			needsPreviewRefresh |= !state.useFreeListEmit;
		}
		ImGui::SameLine();
		ImGui::BeginDisabled(selectedEmitterIndex_ < 0);
		if (ImGui::Button("複製 (Duplicate)##Emitter")) {
			gpuParticle::Emitter copy = state.emitters[selectedEmitterIndex_];
			copy.pendingEmit = false;
			copy.emitTimer = 0.0f;
			copy.randomSeed += 1u;
			state.emitters.push_back(copy);
			selectedEmitterIndex_ = static_cast<int>(state.emitters.size() - 1);
			needsPreviewRefresh |= !state.useFreeListEmit;
		}
		ImGui::EndDisabled();
		ImGui::SameLine();
		ImGui::BeginDisabled(selectedEmitterIndex_ < 0);
		if (ImGui::Button("初期化 (Reset)##Emitter")) {
			const uint32_t particleTypeIndex = state.emitters[selectedEmitterIndex_].particleTypeIndex;
			state.emitters[selectedEmitterIndex_] = gpuParticle::Emitter{};
			state.emitters[selectedEmitterIndex_].particleTypeIndex = particleTypeIndex;
			needsPreviewRefresh |= !state.useFreeListEmit;
		}
		ImGui::EndDisabled();
		ImGui::SameLine();
		ImGui::BeginDisabled(state.emitters.size() <= 1 || selectedEmitterIndex_ < 0);
		if (ImGui::Button("削除 (Remove)##Emitter")) {
			state.emitters.erase(state.emitters.begin() + selectedEmitterIndex_);
			gpuParticle::EnsureDefaultEmitter(state);
			ClampSelection(selectedEmitterIndex_, state.emitters);
			needsPreviewRefresh |= !state.useFreeListEmit;
		}
		ImGui::EndDisabled();
		DrawEmitterList(state, selectedEmitterIndex_);
		ImGui::SeparatorText("エミッター詳細 (Emitter Inspector)");
		needsPreviewRefresh |= !state.useFreeListEmit && DrawEmitterInspector(state, selectedEmitterIndex_);
		ImGui::Text("エミッター生存上限 推定 (Active Limit Approx): %u", state.isEmitterEnabled ? gpuParticle::GetEnabledEmitterEmitCountSum(state) : 0u);

		if (particleTypesChanged) {
			gpuParticle::ClampEmitterParticleTypeIndices(state);
			resources.UploadParticleTypes(state);
		}
		if (needsPreviewRefresh) {
			RequestPreviewRefresh(state);
		}
		if (particleTypesChanged || needsPreviewRefresh) {
			SyncEditingEffectDataFromState(state);
		}

		ImGui::SeparatorText("GPUリソース (Resources)");
		ImGui::Text("未使用リスト準備済み (FreeList Ready): %s", state.isFreeListInitialized ? "true" : "false");
		ImGui::Text("未使用リストUAV番号 (FreeList UAV Index): %u", resources.GetFreeListUavIndex());
		ImGui::Text("未使用リストカウンタ準備 (FreeList Counter Ready): %s", resources.HasFreeListCounter() ? "true" : "false");
		ImGui::Text("未使用残数 推定 (FreeList Remaining Approx): %u", state.freeListRemainingEstimate);
		ImGui::Text("死亡リスト準備済み (DeadList Ready): %s", state.isDeadListReady ? "true" : "false");
		ImGui::Text("死亡リストUAV番号 (DeadList UAV Index): %u", resources.GetDeadListUavIndex());
		ImGui::Text("死亡リストカウンタ準備 (DeadList Counter Ready): %s", resources.HasDeadListCounter() ? "true" : "false");
		ImGui::Text("死亡数 推定 (DeadList Count Approx): %u", state.deadListCountEstimate);
		if (state.isCounterReadbackValid) {
			ImGui::Text("未使用数 実値 (FreeList Actual): %u", state.actualFreeListCount);
			ImGui::Text("死亡数 実値 (DeadList Actual): %u", state.actualDeadListCount);
		} else {
			ImGui::TextUnformatted("未使用数 実値 (FreeList Actual): N/A");
			ImGui::TextUnformatted("死亡数 実値 (DeadList Actual): N/A");
		}
		ImGui::Checkbox("カウンタ自動GPU読込 (Auto Readback Counters)", &state.autoReadbackCounters);
		if (ImGui::Button("カウンタをGPU読込 (Readback Counters)")) {
			gpuParticle::RequestCounterReadback(state);
		}
		ImGui::Text("GPU読込有効 (Readback Valid): %s", state.isCounterReadbackValid ? "true" : "false");
		ImGui::Text("GPU読込待ち (Readback Pending): %s", state.isCounterReadbackPending ? "true" : "false");
		ImGui::Text("パーティクル総数 (Particle Count): %u", gpuParticle::kParticleCount);
		ImGui::Text("描画呼び出し (Draw): DrawInstanced(6, %u, 0, 0)", gpuParticle::kParticleCount);
		ImGui::Text("初期化Dispatchグループ数: %u", gpuParticle::GetDispatchGroupCount(gpuParticle::kParticleCount));
		ImGui::Text("更新Dispatchグループ数: %u", gpuParticle::GetDispatchGroupCount(gpuParticle::kParticleCount));
		ImGui::Text("未使用リスト初期化Dispatchグループ数: %u", gpuParticle::GetDispatchGroupCount(gpuParticle::kParticleCount));
		ImGui::Text("再利用Dispatch (Recycle): %s", state.needsRecycleDispatch ? "pending" : "idle");
		ImGui::Text("発生Dispatch (Emit): %s", state.needsEmitDispatch ? "pending" : "idle");
		ImGui::Text("前回発生Dispatch数 (Last Emit): %u", state.lastEmitDispatchCount);
		ImGui::Text("CS初期化状態 (Initialized By CS): %s", state.needsInitializeDispatch ? "pending" : "done");
		ImGui::Text("パーティクルSRV番号 (Particle SRV): %u", resources.GetParticleSrvIndex());
		ImGui::Text("パーティクルUAV番号 (Particle UAV): %u", resources.GetParticleUavIndex());
		ImGui::Text("種類SRV番号 (Particle Type SRV): %u", resources.GetParticleTypeSrvIndex());
		ImGui::Text("アトラステクスチャ番号 (Atlas Texture): %u", particleTextureIndex);
		ImGui::TextUnformatted("カウンタ実値は少なくとも1フレーム遅れでGPU読込します。パーティクル本体は未読込です。");

		ImGui::SeparatorText("デバッグ操作 (Debug Actions)");
		if (ImGui::Button("未使用リストから発生 (Emit From FreeList)")) {
			gpuParticle::RequestEmit(state);
		}
		if (ImGui::Button("GPUパーティクル再初期化 (Reinitialize)")) {
			RequestPreviewRefresh(state);
		}
		if (ImGui::Button("次シードで再初期化 (Next Seed)")) {
			for (gpuParticle::Emitter& emitter : state.emitters) {
				++emitter.randomSeed;
			}
			RequestPreviewRefresh(state);
		}
		if (ImGui::Button("リスト初期化 / 全再初期化 (Reset All)")) {
			gpuParticle::ResetListsForFreeListMode(state);
			gpuParticle::RequestInitialize(state);
			if (state.useFreeListEmit) {
				gpuParticle::RequestEmit(state);
			}
		}
	}
	debugUiWorkspace::EndPanel();
#else
	(void)state;
	(void)resources;
	(void)renderer;
	(void)particleTextureIndex;
#endif
}

} // namespace ReepEngine
