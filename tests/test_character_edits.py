"""Check rest-space edits without starting Blender or using any pack assets."""
import unittest

try:
    import numpy as np
except ImportError:
    np = None
else:
    from tools.studio.bindings import apply_changes


@unittest.skipUnless(np is not None, "Optional NumPy for testing Blender's mesh math")
class CharacterEdits(unittest.TestCase):
    def setUp(self):
        dtype = np.dtype([("p", "<3f"), ("normal", "4i1"), ("color", "4u1"), ("joint", "u1")])
        self.points = np.zeros(6, dtype)
        self.points["p"] = [(0, 0, 0), (1, 0, 0), (0, 1, 0), (4, 4, 2), (4, 1, 3), (2, 5, 3)]
        self.points["joint"] = [0, 1, 2, 6, 5, 8]
        self.points["normal"][:, 2] = 127
        self.points["color"][:] = (120, 170, 235, 74)
        self.faces = np.array([[0, 1, 2], [3, 4, 5]], np.int32)

    def edit(self, vertex, xyz=(0, 0, 0), rgb=(0, 0, 0)):
        return np.array([vertex]), np.array([xyz], np.float32), np.array([rgb], np.float32)

    def test_movement_updates_normals_but_preserves_rig_and_other_meshes(self):
        old = self.points.copy()
        edit = self.edit(2, (0, 0, 1))
        self.assertEqual(apply_changes(self.points, self.faces, [edit]), 1)
        np.testing.assert_array_equal(self.points["p"][2], [0, 1, 1])
        np.testing.assert_array_equal(self.points["normal"][0], [0, -90, 90, 0])
        np.testing.assert_array_equal(self.points["joint"], old["joint"])
        np.testing.assert_array_equal(self.points[3:], old[3:])

    def test_shared_instances_must_agree_and_color_cannot_overflow(self):
        first = self.edit(1, rgb=(-180, 12, 100))
        self.assertEqual(apply_changes(self.points, self.faces, [first, first]), 1)
        np.testing.assert_array_equal(self.points["color"][1], [0, 182, 255, 74])
        with self.assertRaisesRegex(ValueError, "conflitantes"):
            apply_changes(self.points, self.faces, [first, self.edit(1, (1, 1, 1))])

    def test_reject_index_outside_mesh_or_nonfinite_coordinate(self):
        for invalid in (self.edit(6), self.edit(-1), self.edit(1, (np.nan, 0, 0))):
            with self.assertRaises(ValueError):
                apply_changes(self.points, self.faces, [invalid])
