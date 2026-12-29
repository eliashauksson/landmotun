// What the planes that can be flown look like: a model for each kind (core/flight.hpp).
#pragma once

#include <filesystem>

#include "core/flight.hpp"
#include "io/model_file.hpp"
#include "render/model_view.hpp"

// Must be destroyed while its GL context is still current.
struct PlaneModels {
    lm::ModelRenderer small_plane;
    lm::ModelRenderer jet;

    // Throws std::runtime_error.
    PlaneModels(const std::filesystem::path& shader_dir, const std::filesystem::path& model_dir)
        : small_plane(shader_dir, lm::read_model(model_dir / "plane.model")),
          jet(shader_dir, lm::read_model(model_dir / "jet.model")) {}

    const lm::ModelRenderer& of(const lm::PlaneKind& kind) const {
        return &kind == &lm::jet_plane ? jet : small_plane;
    }
};
