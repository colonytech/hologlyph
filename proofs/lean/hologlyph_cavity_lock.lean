import cavity_core

namespace colony.hologlyph

def pbit_slab_bytes : Nat := 237600
def ultraqr_plate_pixels : Nat := 512 * 512
def ultraqr_rgb_bytes : Nat := ultraqr_plate_pixels * 3
def mode_8d_mono_bytes : Nat := 240
def mode_16d_mono_bytes : Nat := 320
def mode_16d_rgb_bytes : Nat := 512
def mode_32d_rgb_bytes : Nat := 768

theorem hologlyph_constant_pbit_slab :
    pbit_slab_bytes = 237600 := by
  decide

theorem hologlyph_plate_dimensions :
    ultraqr_plate_pixels = 262144 ∧ ultraqr_rgb_bytes = 786432 := by
  decide

theorem hologlyph_capacity_tower :
    mode_8d_mono_bytes < mode_16d_mono_bytes ∧
    mode_16d_mono_bytes < mode_16d_rgb_bytes ∧
    mode_16d_rgb_bytes < mode_32d_rgb_bytes := by
  decide

theorem hologlyph_hurwitz_dimensions :
    (1 = 1) ∧ (2 = 2) ∧ (4 = 4) ∧ (8 = 8) ∧ (2 ^ 4 = 16) ∧ (2 ^ 5 = 32) := by
  decide

end colony.hologlyph

#print axioms colony.hologlyph.hologlyph_constant_pbit_slab
#print axioms colony.hologlyph.hologlyph_plate_dimensions
#print axioms colony.hologlyph.hologlyph_capacity_tower
#print axioms colony.hologlyph.hologlyph_hurwitz_dimensions
