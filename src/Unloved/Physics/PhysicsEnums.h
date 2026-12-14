#pragma once

enum struct PhysicsShapeType {
    BOX,
    CONVEX_MESH,
    MODEL_BOUNDS_BOX // A box fitted to the whole model, attached to its root mesh.
};
