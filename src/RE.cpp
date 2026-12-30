#include "RE.h"

namespace RE
{
	FormID GetFormID(const std::string& a_str)
	{
		if (const auto splitID = REX::STR::SPLIT(a_str, "~"); splitID.size() == 2) {
			const auto  formID = REX::STR::TO_NUM<FormID>(splitID[0], true);
			const auto& modName = splitID[1];
			if (g_mergeMapperInterface) {
				const auto [mergedModName, mergedFormID] = g_mergeMapperInterface->GetNewFormID(modName.c_str(), formID);
				return TESDataHandler::GetSingleton()->LookupFormID(mergedFormID, mergedModName);
			}
			return TESDataHandler::GetSingleton()->LookupFormID(formID, modName);
		}
		if (REX::STR::IS_ONLY_HEX(a_str, true)) {
			return REX::STR::TO_NUM<FormID>(a_str, true);
		}
		if (const auto form = TESForm::LookupByEditorID(a_str)) {
			return form->GetFormID();
		}
		return 0;
	}

	void DisableShadowCasting(NiAVObject* a_root)
	{
		BSVisit::TraverseScenegraphGeometries(a_root, [](BSGeometry* a_geometry) {
#ifdef SKYRIMVR
			const auto shaderProperty = a_geometry->properties[BSGeometry::States::kEffect].get();
#else
			const auto shaderProperty = a_geometry->shaderProperty.get();
#endif
			if (const auto lightingProperty = netimmerse_cast<BSLightingShaderProperty*>(shaderProperty)) {
				lightingProperty->SetFlags(BSShaderProperty::EShaderPropertyFlag8::kCastShadows, false);
			}
			return BSVisit::BSVisitControl::kContinue;
		});
	}

	NiAVObject* GetChildByName(NiNode* a_parent, std::string_view a_name)
	{
		if (!a_parent) {
			return nullptr;
		}
		for (const auto& child : a_parent->children) {
			if (child && child->name == a_name) {
				return child.get();
			}
		}
		return nullptr;
	}

	NiAVObject* GetReferenceAttachRoot(ReferenceEffect* a_referenceEffect)
	{
		if (const auto weapController = skyrim_cast<WeaponEnchantmentController*>(a_referenceEffect->controller)) {
			if (!weapController->shader) {  // missing nullptr check in GetAttachRoot -> crash
				return nullptr;
			}
		}
		return a_referenceEffect->GetAttachRoot();
	}

	TESBoundObject* GetReferenceEffectBase(const TESObjectREFRPtr& a_ref, const ReferenceEffect* a_referenceEffect)
	{
		if (const auto weapController = skyrim_cast<WeaponEnchantmentController*>(a_referenceEffect->controller)) {
			return weapController->lastWeapon;
		}

		if (auto modelEffect = a_referenceEffect->As<ModelReferenceEffect>()) {
			return modelEffect->artObject;
		}
		if (auto shaderReferenceEffect = a_referenceEffect->As<ShaderReferenceEffect>(); shaderReferenceEffect && shaderReferenceEffect->wornObject) {
			return shaderReferenceEffect->wornObject;
		}

		return a_ref->GetBaseObject();
	}

	BGSArtObject* GetCastingArt(const MagicItem* a_magicItem)
	{
		if (!a_magicItem) {
			return nullptr;
		}

		if (const auto avEffect = a_magicItem->GetAVEffect()) {
			return avEffect->data.castingArt;
		}

		return nullptr;
	}

	BGSArtObject* GetCastingArt(const ActorMagicCaster* a_actorMagicCaster)
	{
		if (a_actorMagicCaster->castingArt) {
			return a_actorMagicCaster->castingArt;
		}

		if (auto art = GetCastingArt(a_actorMagicCaster->currentSpell)) {
			return art;
		}

		if (auto actor = a_actorMagicCaster->GetCasterAsActor()) {
			return GetCastingArt(actor->selectedSpells[std::to_underlying(a_actorMagicCaster->castingSource)]);
		}

		return nullptr;
	}

	NiNode* GetCastingArtNode(ActorMagicCaster* a_actorMagicCaster)
	{
		if (auto actor = a_actorMagicCaster->GetCasterAsActor(); actor && actor->IsPlayerRef()) {
			if (actor->Is3rdPersonVisible()) {
				return a_actorMagicCaster->castingArtData.attachedArt.get();  // GetMagicNode doesn't properly detach on first attach
			} else if (auto node = a_actorMagicCaster->GetMagicNode()) {
				if (auto castingNode = GetObjectByName(actor->Get3D(false), node->name)) {
					return castingNode->AsNode();
				}
			}
		}
		return a_actorMagicCaster->GetMagicNode();
	}

	NiAVObject* GetObjectByName(NiAVObject* a_root, std::string_view a_name)
	{
		if (!a_root) {
			return nullptr;
		}

		NiAVObject* object = nullptr;

		BSVisit::TraverseScenegraphObjects(a_root, [a_name, &object](NiAVObject* a_object) -> BSVisit::BSVisitControl {
			if (a_object->name == a_name) {
				object = a_object;
				return BSVisit::BSVisitControl::kStop;
			}
			return BSVisit::BSVisitControl::kContinue;
		});

		return object;
	}

	bool IsDynDOLODForm(const TESObjectREFR* a_ref)
	{
		auto file = a_ref->GetDescriptionOwnerFile();
		return file && (strcmp(file->fileName, "DynDOLOD.esm") == 0 || strcmp(file->fileName, "DynDOLOD.esp") == 0);
	}

	std::pair<NiNode*, NiTransform> GetPointAttachNode(NiNode* a_root)
	{
		NiSwitchNode* switchNode = nullptr;
		BSVisit::TraverseScenegraphObjects(a_root, [&](NiAVObject* a_obj) {
			switchNode = a_obj->AsSwitchNode();
			return switchNode ? BSVisit::BSVisitControl::kStop : BSVisit::BSVisitControl::kContinue;
		});

		auto child = switchNode && !switchNode->children.empty() && switchNode->children[0] ? switchNode->children[0]->AsNode() : nullptr;
		if (!child) {
			return { a_root, NiTransform() };
		}

		NiTransform rootFromChild{};
		for (const NiAVObject* obj = child; obj && obj != a_root; obj = obj->parent) {
			rootFromChild = obj->local * rootFromChild;
		}

		if (!std::isfinite(rootFromChild.scale) || rootFromChild.scale <= 0.0f) {
			return { a_root, NiTransform() };
		}
		return { child, rootFromChild.Invert() };
	}

	bool IsUnderInactiveSwitchNode(NiAVObject* a_obj, const NiAVObject* a_attachNode)
	{
		for (auto child = a_obj; child && child != a_attachNode && child->parent; child = child->parent) {
			const auto switchNode = child->parent->AsSwitchNode();
			if (!switchNode) {
				continue;
			}
			if (switchNode->index < 0 || switchNode->index >= switchNode->children.size() || switchNode->children[static_cast<std::uint16_t>(switchNode->index)].get() != child) {
				return true;
			}
		}
		return false;
	}

	float NiSinQImpl(float a_value)
	{
		static constexpr std::array<float, 512> sineTable = {
			0.0f,
			0.012271538f,
			0.024541229f,
			0.036807224f,
			0.049067676f,
			0.06132074f,
			0.07356457f,
			0.08579731f,
			0.098017134f,
			0.1102222f,
			0.12241066f,
			0.1345807f,
			0.14673047f,
			0.15885815f,
			0.1709619f,
			0.1830399f,
			0.19509034f,
			0.2071114f,
			0.21910127f,
			0.23105815f,
			0.24298023f,
			0.2548657f,
			0.2667128f,
			0.27851975f,
			0.29028472f,
			0.302006f,
			0.3136818f,
			0.32531038f,
			0.33688992f,
			0.34841877f,
			0.3598951f,
			0.3713173f,
			0.38268352f,
			0.39399213f,
			0.40524143f,
			0.41642967f,
			0.4275552f,
			0.43861637f,
			0.44961146f,
			0.46053883f,
			0.47139686f,
			0.48218387f,
			0.4928983f,
			0.5035384f,
			0.51410276f,
			0.5245897f,
			0.53499764f,
			0.545325f,
			0.5555702f,
			0.56573176f,
			0.5758081f,
			0.5857978f,
			0.5956992f,
			0.6055109f,
			0.61523145f,
			0.62485933f,
			0.6343931f,
			0.6438313f,
			0.6531726f,
			0.6624155f,
			0.6715587f,
			0.6806007f,
			0.68954027f,
			0.69837594f,
			0.7071065f,
			0.7157305f,
			0.72424674f,
			0.7326539f,
			0.74095076f,
			0.74913603f,
			0.75720847f,
			0.7651669f,
			0.7730101f,
			0.7807368f,
			0.788346f,
			0.79583645f,
			0.8032071f,
			0.81045675f,
			0.81758434f,
			0.82458884f,
			0.8314692f,
			0.83822423f,
			0.8448531f,
			0.8513548f,
			0.85772824f,
			0.8639725f,
			0.87008667f,
			0.8760698f,
			0.881921f,
			0.88763934f,
			0.89322406f,
			0.89867425f,
			0.9039891f,
			0.90916777f,
			0.9142096f,
			0.91911376f,
			0.9238794f,
			0.928506f,
			0.9329927f,
			0.93733895f,
			0.941544f,
			0.9456073f,
			0.94952816f,
			0.953306f,
			0.95694035f,
			0.9604305f,
			0.9637761f,
			0.9669765f,
			0.97003126f,
			0.97293997f,
			0.97570217f,
			0.9783174f,
			0.98078537f,
			0.98310554f,
			0.98527765f,
			0.98730147f,
			0.98917663f,
			0.99090266f,
			0.99247956f,
			0.99390703f,
			0.9951848f,
			0.9963127f,
			0.9972905f,
			0.99811816f,
			0.9987955f,
			0.9993224f,
			0.9996988f,
			0.9999247f,
			1.0f,
			0.9999247f,
			0.99969876f,
			0.99932235f,
			0.9987954f,
			0.9981181f,
			0.9972904f,
			0.99631256f,
			0.99518466f,
			0.99390686f,
			0.9924794f,
			0.9909025f,
			0.98917633f,
			0.98730123f,
			0.9852775f,
			0.98310524f,
			0.980785f,
			0.97831714f,
			0.9757018f,
			0.97293967f,
			0.9700309f,
			0.96697617f,
			0.96377563f,
			0.9604301f,
			0.9569399f,
			0.9533056f,
			0.9495276f,
			0.94560677f,
			0.94154346f,
			0.9373384f,
			0.93299216f,
			0.9285054f,
			0.9238788f,
			0.9191131f,
			0.914209f,
			0.90916723f,
			0.9039885f,
			0.89867365f,
			0.8932234f,
			0.8876387f,
			0.88192034f,
			0.87606907f,
			0.87008595f,
			0.86397177f,
			0.85772747f,
			0.851354f,
			0.8448523f,
			0.83822346f,
			0.83146834f,
			0.824588f,
			0.81758344f,
			0.8104558f,
			0.8032061f,
			0.79583544f,
			0.7883449f,
			0.7807357f,
			0.7730088f,
			0.76516557f,
			0.75720716f,
			0.74913466f,
			0.74094933f,
			0.7326524f,
			0.7242452f,
			0.7157289f,
			0.7071048f,
			0.6983742f,
			0.6895385f,
			0.68059886f,
			0.6715568f,
			0.66241354f,
			0.6531705f,
			0.64382917f,
			0.6343909f,
			0.624857f,
			0.61522907f,
			0.6055085f,
			0.5956967f,
			0.5857952f,
			0.5758055f,
			0.565729f,
			0.5555674f,
			0.5453221f,
			0.5349947f,
			0.52458674f,
			0.5140997f,
			0.50353533f,
			0.49289507f,
			0.4821806f,
			0.47139347f,
			0.4605354f,
			0.44960797f,
			0.43861282f,
			0.42755163f,
			0.41642603f,
			0.40523773f,
			0.3939884f,
			0.38267976f,
			0.37131345f,
			0.35989127f,
			0.34841484f,
			0.336886f,
			0.32530636f,
			0.31367776f,
			0.30200192f,
			0.2902806f,
			0.27851558f,
			0.26670858f,
			0.25486144f,
			0.2429759f,
			0.2310538f,
			0.21909688f,
			0.20710696f,
			0.19508587f,
			0.18303539f,
			0.17095734f,
			0.15885356f,
			0.14672585f,
			0.13457604f,
			0.12240596f,
			0.11021745f,
			0.09801234f,
			0.085792474f,
			0.07355969f,
			0.061315827f,
			0.04906273f,
			0.03680224f,
			0.024536205f,
			0.012266479f,
			-5.094213e-06f,
			-0.012276667f,
			-0.02454639f,
			-0.036812417f,
			-0.0490729f,
			-0.061325993f,
			-0.07356986f,
			-0.08580263f,
			-0.09802249f,
			-0.110227585f,
			-0.12241608f,
			-0.13458614f,
			-0.14673592f,
			-0.15886362f,
			-0.17096739f,
			-0.18304542f,
			-0.19509587f,
			-0.20711695f,
			-0.21910682f,
			-0.23106371f,
			-0.2429858f,
			-0.2548713f,
			-0.26671842f,
			-0.27852535f,
			-0.29029036f,
			-0.30201164f,
			-0.31368744f,
			-0.325316f,
			-0.33689559f,
			-0.3484244f,
			-0.35990077f,
			-0.37132293f,
			-0.38268918f,
			-0.3939978f,
			-0.40524706f,
			-0.4164353f,
			-0.42756084f,
			-0.43862197f,
			-0.44961706f,
			-0.46054444f,
			-0.47140247f,
			-0.48218948f,
			-0.4929039f,
			-0.50354403f,
			-0.5141084f,
			-0.5245953f,
			-0.53500324f,
			-0.54533064f,
			-0.55557585f,
			-0.5657374f,
			-0.5758138f,
			-0.5858034f,
			-0.59570485f,
			-0.60551655f,
			-0.61523706f,
			-0.62486494f,
			-0.6343987f,
			-0.643837f,
			-0.6531782f,
			-0.6624211f,
			-0.6715643f,
			-0.68060625f,
			-0.68954575f,
			-0.6983814f,
			-0.70711195f,
			-0.715736f,
			-0.72425216f,
			-0.73265934f,
			-0.7409561f,
			-0.74914134f,
			-0.7572138f,
			-0.7651721f,
			-0.77301526f,
			-0.780742f,
			-0.7883511f,
			-0.7958416f,
			-0.80321217f,
			-0.81046176f,
			-0.8175893f,
			-0.8245937f,
			-0.831474f,
			-0.838229f,
			-0.8448578f,
			-0.85135937f,
			-0.8577328f,
			-0.86397696f,
			-0.870091f,
			-0.876074f,
			-0.8819251f,
			-0.8876434f,
			-0.893228f,
			-0.8986781f,
			-0.9039929f,
			-0.90917146f,
			-0.9142132f,
			-0.9191172f,
			-0.92388284f,
			-0.92850924f,
			-0.9329959f,
			-0.93734205f,
			-0.941547f,
			-0.94561017f,
			-0.94953096f,
			-0.9533087f,
			-0.9569429f,
			-0.960433f,
			-0.9637785f,
			-0.9669788f,
			-0.9700334f,
			-0.972942f,
			-0.9757041f,
			-0.9783193f,
			-0.98078704f,
			-0.9831072f,
			-0.9852792f,
			-0.9873029f,
			-0.9891778f,
			-0.99090385f,
			-0.99248064f,
			-0.99390805f,
			-0.9951857f,
			-0.99631345f,
			-0.9972912f,
			-0.99811864f,
			-0.99879587f,
			-0.9993227f,
			-0.99969906f,
			-0.99992484f,
			-1.0f,
			-0.99992466f,
			-0.9996986f,
			-0.999322f,
			-0.998795f,
			-0.9981175f,
			-0.9972898f,
			-0.9963118f,
			-0.99518377f,
			-0.9939059f,
			-0.9924784f,
			-0.9909013f,
			-0.9891751f,
			-0.98729986f,
			-0.9852759f,
			-0.9831037f,
			-0.98078334f,
			-0.97831535f,
			-0.9756999f,
			-0.9729376f,
			-0.97002876f,
			-0.9669739f,
			-0.96377337f,
			-0.9604277f,
			-0.9569373f,
			-0.9533029f,
			-0.94952494f,
			-0.94560397f,
			-0.94154054f,
			-0.9373354f,
			-0.932989f,
			-0.9285022f,
			-0.9238755f,
			-0.9191097f,
			-0.91420543f,
			-0.90916353f,
			-0.9039847f,
			-0.8986697f,
			-0.8932195f,
			-0.88763463f,
			-0.88191617f,
			-0.87606484f,
			-0.8700816f,
			-0.8639673f,
			-0.85772294f,
			-0.8513494f,
			-0.8448476f,
			-0.8382186f,
			-0.8314634f,
			-0.82458293f,
			-0.8175783f,
			-0.81045055f,
			-0.8032008f,
			-0.79583f,
			-0.7883394f,
			-0.78073007f,
			-0.77300316f,
			-0.76515985f,
			-0.7572013f,
			-0.7491287f,
			-0.7409433f,
			-0.73264635f,
			-0.724239f,
			-0.7157226f,
			-0.7070985f,
			-0.6983678f,
			-0.689532f,
			-0.6805923f,
			-0.67155015f,
			-0.6624068f,
			-0.6531638f,
			-0.6438224f,
			-0.634384f,
			-0.62485003f,
			-0.61522204f,
			-0.60550135f,
			-0.59568954f,
			-0.58578795f,
			-0.57579815f,
			-0.5657217f,
			-0.55556f,
			-0.5453146f,
			-0.53498715f,
			-0.5245791f,
			-0.514092f,
			-0.5035276f,
			-0.4928873f,
			-0.48217276f,
			-0.47138563f,
			-0.46052748f,
			-0.4496f,
			-0.4386048f,
			-0.42754358f,
			-0.41641793f,
			-0.4052296f,
			-0.39398023f,
			-0.38267154f,
			-0.3713052f,
			-0.35988295f,
			-0.3484065f,
			-0.33687758f,
			-0.32529795f,
			-0.3136693f,
			-0.30199343f,
			-0.2902721f,
			-0.278507f,
			-0.2667f,
			-0.25485283f,
			-0.24296726f,
			-0.23104513f,
			-0.21908818f,
			-0.20709825f,
			-0.19507714f,
			-0.18302663f,
			-0.17094857f,
			-0.15884475f,
			-0.14671703f,
			-0.1345672f,
			-0.122397125f,
			-0.1102086f,
			-0.098003484f,
			-0.08578361f,
			-0.07355081f,
			-0.061306935f,
			-0.049053825f,
			-0.036793333f,
			-0.024527298f,
			-0.01225757f,
		};
		return sineTable[static_cast<std::uint32_t>(a_value) & 511];
	}

	float NiCosQImpl(float a_value)
	{
		static constexpr std::array<float, 512> cosineTable = {
			1.0,
			0.99992466f,
			0.9996988f,
			0.99932235f,
			0.9987955f,
			0.9981181f,
			0.9972905f,
			0.9963126f,
			0.9951848f,
			0.9939069f,
			0.99247956f,
			0.9909026f,
			0.9891765f,
			0.9873014f,
			0.98527765f,
			0.98310554f,
			0.98078525f,
			0.9783174f,
			0.97570217f,
			0.97293997f,
			0.97003126f,
			0.9669765f,
			0.96377605f,
			0.9604305f,
			0.95694035f,
			0.953306f,
			0.94952816f,
			0.9456073f,
			0.941544f,
			0.93733895f,
			0.93299276f,
			0.928506f,
			0.9238795f,
			0.9191138f,
			0.9142097f,
			0.90916795f,
			0.9039892f,
			0.89867437f,
			0.8932243f,
			0.8876396f,
			0.8819212f,
			0.87607f,
			0.8700869f,
			0.8639727f,
			0.8577286f,
			0.85135514f,
			0.8448535f,
			0.83822477f,
			0.83146966f,
			0.8245894f,
			0.8175848f,
			0.8104572f,
			0.80320764f,
			0.79583704f,
			0.7883465f,
			0.78073746f,
			0.7730107f,
			0.7651675f,
			0.757209f,
			0.74913657f,
			0.7409514f,
			0.7326545f,
			0.72424734f,
			0.7157312f,
			0.7071071f,
			0.6983766f,
			0.68954086f,
			0.6806013f,
			0.6715594f,
			0.6624162f,
			0.65317327f,
			0.6438321f,
			0.6343938f,
			0.62486f,
			0.6152321f,
			0.60551155f,
			0.59569997f,
			0.5857985f,
			0.57580876f,
			0.5657326f,
			0.55557096f,
			0.5453257f,
			0.5349983f,
			0.5245904f,
			0.5141034f,
			0.503539f,
			0.4928988f,
			0.48218435f,
			0.47139725f,
			0.4605392f,
			0.44961178f,
			0.43861666f,
			0.4275555f,
			0.41642994f,
			0.40524167f,
			0.39399236f,
			0.38268372f,
			0.37131745f,
			0.35989526f,
			0.34841886f,
			0.33689f,
			0.3253104f,
			0.31368184f,
			0.302006f,
			0.2902847f,
			0.2785197f,
			0.26671273f,
			0.2548656f,
			0.24298008f,
			0.23105797f,
			0.21910107f,
			0.20711116f,
			0.19509009f,
			0.1830396f,
			0.17096157f,
			0.1588578f,
			0.1467301f,
			0.13458028f,
			0.12241022f,
			0.11022172f,
			0.09801662f,
			0.08579675f,
			0.07356397f,
			0.06132011f,
			0.049067013f,
			0.036806528f,
			0.024540495f,
			0.01227077f,
			-8.026785e-07f,
			-0.012272376f,
			-0.0245421f,
			-0.03680813f,
			-0.049068615f,
			-0.06132171f,
			-0.07356557f,
			-0.08579836f,
			-0.09801822f,
			-0.110223316f,
			-0.12241182f,
			-0.13458188f,
			-0.14673169f,
			-0.15885939f,
			-0.17096317f,
			-0.18304119f,
			-0.19509166f,
			-0.20711274f,
			-0.21910264f,
			-0.23105954f,
			-0.24298164f,
			-0.25486714f,
			-0.26671427f,
			-0.27852124f,
			-0.29028624f,
			-0.30200756f,
			-0.31368336f,
			-0.32531196f,
			-0.33689153f,
			-0.34842038f,
			-0.35989678f,
			-0.37131894f,
			-0.3826852f,
			-0.39399382f,
			-0.40524313f,
			-0.4164314f,
			-0.42755696f,
			-0.43861812f,
			-0.44961324f,
			-0.46054062f,
			-0.47139868f,
			-0.4821857f,
			-0.49290013f,
			-0.50354034f,
			-0.5141047f,
			-0.5245917f,
			-0.5349996f,
			-0.545327f,
			-0.5555723f,
			-0.56573385f,
			-0.57581025f,
			-0.58579993f,
			-0.5957014f,
			-0.60551316f,
			-0.6152337f,
			-0.6248616f,
			-0.6343954f,
			-0.64383364f,
			-0.65317494f,
			-0.6624179f,
			-0.67156106f,
			-0.68060315f,
			-0.68954265f,
			-0.6983784f,
			-0.7071089f,
			-0.71573293f,
			-0.7242492f,
			-0.73265636f,
			-0.74095327f,
			-0.7491385f,
			-0.75721097f,
			-0.7651694f,
			-0.7730125f,
			-0.7807393f,
			-0.7883485f,
			-0.79583895f,
			-0.80320954f,
			-0.8104592f,
			-0.81758684f,
			-0.8245913f,
			-0.83147156f,
			-0.8382267f,
			-0.84485555f,
			-0.85135716f,
			-0.85773057f,
			-0.86397475f,
			-0.8700889f,
			-0.876072f,
			-0.8819231f,
			-0.88764143f,
			-0.8932261f,
			-0.8986762f,
			-0.90399104f,
			-0.9091697f,
			-0.91421145f,
			-0.91911554f,
			-0.9238812f,
			-0.9285077f,
			-0.93299437f,
			-0.9373405f,
			-0.94154555f,
			-0.94560874f,
			-0.9495295f,
			-0.9533074f,
			-0.9569416f,
			-0.9604318f,
			-0.9637773f,
			-0.9669777f,
			-0.97003233f,
			-0.97294104f,
			-0.9757031f,
			-0.9783184f,
			-0.9807862f,
			-0.9831064f,
			-0.9852785f,
			-0.9873022f,
			-0.9891772f,
			-0.99090326f,
			-0.99248016f,
			-0.9939076f,
			-0.99518526f,
			-0.996313f,
			-0.99729085f,
			-0.99811846f,
			-0.9987957f,
			-0.9993226f,
			-0.99969894f,
			-0.9999247f,
			-1.0f,
			-0.99992466f,
			-0.9996987f,
			-0.9993222f,
			-0.9987952f,
			-0.9981178f,
			-0.99729013f,
			-0.99631214f,
			-0.9951842f,
			-0.9939064f,
			-0.9924789f,
			-0.9909018f,
			-0.9891757f,
			-0.9873005f,
			-0.9852767f,
			-0.98310447f,
			-0.9807842f,
			-0.9783162f,
			-0.97570086f,
			-0.9729386f,
			-0.97002983f,
			-0.966975f,
			-0.96377444f,
			-0.96042883f,
			-0.9569386f,
			-0.95330423f,
			-0.9495263f,
			-0.9456054f,
			-0.941542f,
			-0.9373369f,
			-0.93299055f,
			-0.92850375f,
			-0.9238771f,
			-0.9191114f,
			-0.9142072f,
			-0.9091653f,
			-0.9039866f,
			-0.8986716f,
			-0.8932214f,
			-0.8876366f,
			-0.8819182f,
			-0.8760669f,
			-0.8700837f,
			-0.86396945f,
			-0.85772514f,
			-0.8513516f,
			-0.84484994f,
			-0.83822095f,
			-0.8314657f,
			-0.8245854f,
			-0.8175808f,
			-0.81045306f,
			-0.80320334f,
			-0.7958326f,
			-0.788342f,
			-0.78073275f,
			-0.7730059f,
			-0.7651626f,
			-0.7572041f,
			-0.74913156f,
			-0.7409462f,
			-0.73264927f,
			-0.724242f,
			-0.7157256f,
			-0.70710146f,
			-0.6983709f,
			-0.6895351f,
			-0.68059546f,
			-0.6715533f,
			-0.66241f,
			-0.653167f,
			-0.64382565f,
			-0.63438725f,
			-0.6248534f,
			-0.61522543f,
			-0.6055048f,
			-0.59569293f,
			-0.5857914f,
			-0.5758017f,
			-0.5657252f,
			-0.55556357f,
			-0.54531825f,
			-0.5349908f,
			-0.52458274f,
			-0.5140957f,
			-0.5035313f,
			-0.492891f,
			-0.4821765f,
			-0.4713894f,
			-0.4605313f,
			-0.44960383f,
			-0.43860868f,
			-0.42754745f,
			-0.41642183f,
			-0.4052335f,
			-0.39398417f,
			-0.3826755f,
			-0.3713092f,
			-0.35988694f,
			-0.34841052f,
			-0.33688164f,
			-0.325302f,
			-0.31367338f,
			-0.3019975f,
			-0.29027617f,
			-0.27851114f,
			-0.26670414f,
			-0.25485697f,
			-0.24297144f,
			-0.2310493f,
			-0.21909237f,
			-0.20710245f,
			-0.19508134f,
			-0.18303084f,
			-0.1709528f,
			-0.158849f,
			-0.14672127f,
			-0.13457146f,
			-0.12240139f,
			-0.11021287f,
			-0.09800775f,
			-0.085787885f,
			-0.07355509f,
			-0.061311215f,
			-0.049058113f,
			-0.03679762f,
			-0.02453159f,
			-0.012261862f,
			9.711589e-06f,
			0.012281284f,
			0.024551008f,
			0.036817033f,
			0.049077515f,
			0.061330605f,
			0.07357445f,
			0.08580723f,
			0.09802708f,
			0.11023217f,
			0.12242065f,
			0.13459072f,
			0.1467405f,
			0.15886818f,
			0.17097194f,
			0.18304995f,
			0.1951004f,
			0.20712146f,
			0.21911134f,
			0.23106821f,
			0.24299029f,
			0.25487575f,
			0.26672286f,
			0.2785298f,
			0.29029477f,
			0.30201605f,
			0.31369182f,
			0.32532036f,
			0.3368999f,
			0.34842873f,
			0.35990506f,
			0.37132722f,
			0.38269344f,
			0.39400202f,
			0.4052513f,
			0.4164395f,
			0.427565f,
			0.43862614f,
			0.4496212f,
			0.46054855f,
			0.47140655f,
			0.48219353f,
			0.4929079f,
			0.5035481f,
			0.5141124f,
			0.5245993f,
			0.5350072f,
			0.5453345f,
			0.5555797f,
			0.56574124f,
			0.5758176f,
			0.5858072f,
			0.59570855f,
			0.60552025f,
			0.61524075f,
			0.6248686f,
			0.6344023f,
			0.6438405f,
			0.65318173f,
			0.6624246f,
			0.6715677f,
			0.6806097f,
			0.68954915f,
			0.69838476f,
			0.70711523f,
			0.7157392f,
			0.7242554f,
			0.73266244f,
			0.7409592f,
			0.74914443f,
			0.7572168f,
			0.7651751f,
			0.77301824f,
			0.7807449f,
			0.788354f,
			0.7958444f,
			0.8032149f,
			0.8104645f,
			0.81759197f,
			0.82459635f,
			0.83147657f,
			0.83823156f,
			0.84486026f,
			0.85136175f,
			0.8577351f,
			0.8639792f,
			0.8700932f,
			0.8760762f,
			0.88192725f,
			0.8876455f,
			0.8932301f,
			0.8986801f,
			0.9039948f,
			0.90917337f,
			0.91421497f,
			0.919119f,
			0.9238845f,
			0.9285109f,
			0.9329975f,
			0.9373436f,
			0.94154847f,
			0.9456116f,
			0.94953233f,
			0.95331f,
			0.9569442f,
			0.96043426f,
			0.9637797f,
			0.96697986f,
			0.97003454f,
			0.97294307f,
			0.97570515f,
			0.9783202f,
			0.980788f,
			0.983108f,
			0.98528004f,
			0.9873036f,
			0.98917854f,
			0.9909045f,
			0.99248123f,
			0.9939085f,
			0.9951861f,
			0.9963138f,
			0.9972915f,
			0.99811894f,
			0.9987961f,
			0.99932295f,
			0.9996992f,
			0.9999249f,
		};
		return cosineTable[static_cast<std::uint32_t>(a_value) & 511];
	}

	float NiSinQ(float a_radians)
	{
		return NiSinQImpl((512.0f / NI_TWO_PI) * a_radians);
	}

	float NiCosQ(float a_radians)
	{
		return NiCosQImpl((512.0f / NI_TWO_PI) * a_radians);
	}

	OBJECT_TYPE StringToObjectType(std::string_view a_str)
	{
		static constexpr frozen::unordered_map<std::string_view, OBJECT_TYPE, 103> objectTypeNames = {
			{ "Activator", OBJECT_TYPE::kActivator },
			{ "Armor", OBJECT_TYPE::kArmor },
			{ "Book", OBJECT_TYPE::kBook },
			{ "Container", OBJECT_TYPE::kContainer },
			{ "Door", OBJECT_TYPE::kDoor },
			{ "Ingredient", OBJECT_TYPE::kIngredient },
			{ "Light", OBJECT_TYPE::kLight },
			{ "MiscItem", OBJECT_TYPE::kMiscItem },
			{ "Static", OBJECT_TYPE::kStatic },
			{ "Grass", OBJECT_TYPE::kGrass },
			{ "Tree", OBJECT_TYPE::kTree },
			{ "Weapon", OBJECT_TYPE::kWeapon },
			{ "Actor", OBJECT_TYPE::kActor },
			{ "LeveledCharacter", OBJECT_TYPE::kLeveledCharacter },
			{ "Spell", OBJECT_TYPE::kSpell },
			{ "Enchantment", OBJECT_TYPE::kEnchantment },
			{ "Potion", OBJECT_TYPE::kPotion },
			{ "LeveledItem", OBJECT_TYPE::kLeveledItem },
			{ "Key", OBJECT_TYPE::kKey },
			{ "Ammo", OBJECT_TYPE::kAmmo },
			{ "Flora", OBJECT_TYPE::kFlora },
			{ "Furniture", OBJECT_TYPE::kFurniture },
			{ "Sound Marker", OBJECT_TYPE::kSoundMarker },
			{ "LandTexture", OBJECT_TYPE::kLandTexture },
			{ "CombatStyle", OBJECT_TYPE::kCombatStyle },
			{ "LoadScreen", OBJECT_TYPE::kLoadScreen },
			{ "LeveledSpell", OBJECT_TYPE::kLeveledSpell },
			{ "AnimObject", OBJECT_TYPE::kAnimObject },
			{ "WaterType", OBJECT_TYPE::kWaterType },
			{ "IdleMarker", OBJECT_TYPE::kIdleMarker },
			{ "EffectShader", OBJECT_TYPE::kEffectShader },
			{ "Projectile", OBJECT_TYPE::kProjectile },
			{ "TalkingActivator", OBJECT_TYPE::kTalkingActivator },
			{ "Explosion", OBJECT_TYPE::kExplosion },
			{ "TextureSet", OBJECT_TYPE::kTextureSet },
			{ "Debris", OBJECT_TYPE::kDebris },
			{ "MenuIcon", OBJECT_TYPE::kMenuIcon },
			{ "FormList", OBJECT_TYPE::kFormList },
			{ "Perk", OBJECT_TYPE::kPerk },
			{ "BodyPartData", OBJECT_TYPE::kBodyPartData },
			{ "AddOnNode", OBJECT_TYPE::kAddOnNode },
			{ "MovableStatic", OBJECT_TYPE::kMovableStatic },
			{ "CameraShot", OBJECT_TYPE::kCameraShot },
			{ "ImpactData", OBJECT_TYPE::kImpactData },
			{ "ImpactDataSet", OBJECT_TYPE::kImpactDataSet },
			{ "Quest", OBJECT_TYPE::kQuest },
			{ "Package", OBJECT_TYPE::kPackage },
			{ "VoiceType", OBJECT_TYPE::kVoiceType },
			{ "Class", OBJECT_TYPE::kClass },
			{ "Race", OBJECT_TYPE::kRace },
			{ "Eyes", OBJECT_TYPE::kEyes },
			{ "HeadPart", OBJECT_TYPE::kHeadPart },
			{ "Faction", OBJECT_TYPE::kFaction },
			{ "Note", OBJECT_TYPE::kNote },
			{ "Weather", OBJECT_TYPE::kWeather },
			{ "Climate", OBJECT_TYPE::kClimate },
			{ "ArmorAddon", OBJECT_TYPE::kArmorAddon },
			{ "Global", OBJECT_TYPE::kGlobal },
			{ "Imagespace", OBJECT_TYPE::kImagespace },
			{ "Imagespace Modifier", OBJECT_TYPE::kImagespaceModifier },
			{ "Encounter Zone", OBJECT_TYPE::kEncounterZone },
			{ "Message", OBJECT_TYPE::kMessage },
			{ "Constructible Object", OBJECT_TYPE::kConstructibleObject },
			{ "Acoustic Space", OBJECT_TYPE::kAcousticSpace },
			{ "Ragdoll", OBJECT_TYPE::kRagdoll },
			{ "Script", OBJECT_TYPE::kScript },
			{ "Magic Effect", OBJECT_TYPE::kMagicEffect },
			{ "Music Type", OBJECT_TYPE::kMusicType },
			{ "Static Collection", OBJECT_TYPE::kStaticCollection },
			{ "Keyword", OBJECT_TYPE::kKeyword },
			{ "Location", OBJECT_TYPE::kLocation },
			{ "Location Ref Type", OBJECT_TYPE::kLocationRefType },
			{ "Footstep", OBJECT_TYPE::kFootstep },
			{ "Footstep Set", OBJECT_TYPE::kFootstepSet },
			{ "Material Type", OBJECT_TYPE::kMaterialType },
			{ "Actor Action", OBJECT_TYPE::kActorAction },
			{ "Music Track", OBJECT_TYPE::kMusicTrack },
			{ "Word of Power", OBJECT_TYPE::kWordofPower },
			{ "Shout", OBJECT_TYPE::kShout },
			{ "Relationship", OBJECT_TYPE::kRelationship },
			{ "Equip Slot", OBJECT_TYPE::kEquipSlot },
			{ "Association Type", OBJECT_TYPE::kAssociationType },
			{ "Outfit", OBJECT_TYPE::kOutfit },
			{ "Art Object", OBJECT_TYPE::kArtObject },
			{ "Material Object", OBJECT_TYPE::kMaterialObject },
			{ "Lighting Template", OBJECT_TYPE::kLightingTemplate },
			{ "Shader Particle Geometry", OBJECT_TYPE::kShaderParticleGeometry },
			{ "Visual Effect", OBJECT_TYPE::kVisualEffect },
			{ "Apparatus", OBJECT_TYPE::kApparatus },
			{ "Movement Type", OBJECT_TYPE::kMovementType },
			{ "Hazard", OBJECT_TYPE::kHazard },
			{ "SM Event Node", OBJECT_TYPE::kSMEventNode },
			{ "Sound Descriptor", OBJECT_TYPE::kSoundDescriptor },
			{ "Dual Cast Data", OBJECT_TYPE::kDualCastData },
			{ "Sound Category", OBJECT_TYPE::kSoundCategory },
			{ "Soul Gem", OBJECT_TYPE::kSoulGem },
			{ "Sound Output Model", OBJECT_TYPE::kSoundOutputModel },
			{ "Collision Layer", OBJECT_TYPE::kCollisionLayer },
			{ "Scroll", OBJECT_TYPE::kScroll },
			{ "ColorForm", OBJECT_TYPE::kColorForm },
			{ "Reverb Parameters", OBJECT_TYPE::kReverbParameters },
			{ "LensFlare", OBJECT_TYPE::kLensFlare },
			{ "VolumetricLighting", OBJECT_TYPE::kVolumetricLighting },
		};

		if (const auto it = objectTypeNames.find(a_str); it != objectTypeNames.end()) {
			return it->second;
		}

		if (const auto formType = StringToFormType(a_str); formType != FormType::None) {
			return FormTypeToObjectType(formType);
		}

		return OBJECT_TYPE::kInvalid;
	}

	NiMatrix3 ToMatrix(const NiPoint3& a_point)
	{
		NiMatrix3 input;
		input.SetEulerAnglesXYZ(deg_to_rad(a_point.x), deg_to_rad(a_point.y), deg_to_rad(a_point.z));
		return input;
	}

	bool ToggleMasterParticleAddonNodes(const NiNode* a_node, bool a_enable)
	{
		using func_t = decltype(&ToggleMasterParticleAddonNodes);
		static REL::Relocation<func_t> func{ RELOCATION_ID(13260, 13411) };
		return func(a_node, a_enable);
	}

	void UpdateShadowLightRooms(const NiPointLight* a_light)
	{
		const auto shadowSceneNode = BSShaderManager::State::GetSingleton().shadowSceneNode[0];
		if (!shadowSceneNode) {
			return;
		}

		// a light the scene already has is not added twice, only filed under its rooms again
		BSSpinLockGuard locker(shadowSceneNode->lightQueueLock);
		for (auto& bsLight : shadowSceneNode->activeShadowLights) {
			if (bsLight && bsLight->light.get() == a_light) {
				shadowSceneNode->AddLight(bsLight.get());
				return;
			}
		}
	}

	void UpdateLight(TESObjectLIGH* a_light, const NiPointer<NiPointLight>& a_ptLight, TESObjectREFR* a_ref, float a_wantDimmer)
	{
		using func_t = decltype(&UpdateLight);
		static REL::Relocation<func_t> func{ RELOCATION_ID(17212, 17614) };
		func(a_light, a_ptLight, a_ref, a_wantDimmer);
	}

	void UpdateRegionEmittance(NiColor& a_color, TESRegion* a_region)
	{
		using namespace literals;

		auto weather = a_region->currentWeather;
		if (!weather) {
			weather = a_region->SelectWeather();
			if (weather) {
				a_region->SetCurrentWeather(weather);
			}
		}
		if (!weather) {
			if (auto defaultWeather = TESForm::LookupByID<TESWeather>(0x15E)) {
				weather = defaultWeather;
			}
		}
		if (weather) {
			Sky::COLOR_BLEND      colorBlend{};
			TESWeather::ColorTime time1{};
			TESWeather::ColorTime time2{};

			auto sky = Sky::GetSingleton();
			sky->FillColorBlend(colorBlend, weather, 1.0f, time1, time2);
			sky->FillColorBlendColors(colorBlend, weather, nullptr, TESWeather::ColorType::kEffectLighting, time1, time2);
			sky->SetColor(a_color, &colorBlend, sky->flash * "fWeatherFlashDirectional"_gs.value_or(1.0f));
		}
	}

	void WrapRotation(NiPoint3& a_rotation)
	{
		constexpr auto wrap_angle = [](float& angle) {
			angle = deg_to_rad(angle);
			while (angle > NI_TWO_PI) {
				angle -= NI_TWO_PI;
			}
			while (angle < 0) {
				angle += NI_TWO_PI;
			}
		};

		wrap_angle(a_rotation.x);
		wrap_angle(a_rotation.y);
		wrap_angle(a_rotation.z);
	}
}
