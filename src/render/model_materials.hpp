#pragma once

// Internal: resolving a studio model's texture references to material names.

#include "openbl/formats/mdl.hpp"
#include "openbl/formats/path.hpp"
#include "openbl/render/asset_source.hpp"

#include <string>
#include <optional>
#include <vector>

namespace openbl::render::detail {

// Material name (relative to materials/, no extension) for a model texture:
// the first texture directory where the .vmt exists, else the first candidate.
inline std::string model_material_name(const AssetSource& assets, const formats::MdlFile& mdl, std::int32_t texture) {
    if (static_cast<std::size_t>(texture) >= mdl.textures.size()) {
        return {};
    }
    const std::string& tex = mdl.textures[static_cast<std::size_t>(texture)];
    std::string first;
    for (const std::string& dir : mdl.texture_dirs) {
        const std::string name = formats::normalize_game_path(dir + "/" + tex);
        if (first.empty()) {
            first = name;
        }
        if (assets.exists("materials/" + name + ".vmt")) {
            return name;
        }
    }
    // The throwing star's projectile (cut content, built by OpenBL:
    // docs/scripting/melee.md#throwing-stars) names "oldchrome", which was
    // never shipped; the star's own material was.
    if (formats::normalize_game_path(mdl.name).ends_with("weapons/projectile/star_proj.mdl") &&
        assets.exists("materials/models/weapons/throwing_star/throwingstar.vmt")) {
        return "models/weapons/throwing_star/throwingstar";
    }
    return first.empty() ? formats::normalize_game_path(tex) : first;
}

// Keep lookups local to one model build, including its map-specific pakfile.
class ModelMaterials {
public:
    ModelMaterials(const AssetSource& assets, const formats::MdlFile& mdl)
        : assets_(assets), mdl_(mdl), names_(mdl.textures.size()) {}

    const std::string& operator()(std::int32_t texture) {
        const auto i = static_cast<std::size_t>(texture);
        if (i >= names_.size()) {
            static const std::string empty;
            return empty;
        }
        if (!names_[i]) {
            names_[i] = model_material_name(assets_, mdl_, texture);
        }
        return *names_[i];
    }

private:
    const AssetSource& assets_;
    const formats::MdlFile& mdl_;
    std::vector<std::optional<std::string>> names_;
};

} // namespace openbl::render::detail
