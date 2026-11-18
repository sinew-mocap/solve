/-!
# `Drape.ShoeFit` — what the rigid shoe fit's objective means

`tests/shoe_fit/fit_shoe.cpp` moves one shoe as a rigid body so the foot stops clipping through it. Its objective is the sum of a clipping term over
the foot-vertex depths (the distance a vertex lies outside the shell, along a ray that meets the shell face-on) and `λ` times the squared size of the move.
The C++ uses pseudo-Huber on the clipping term and `Float`; this file proves the properties the fit relies on for any penalty that is zero for a
non-positive depth and positive otherwise, with the square standing in for the penalty, over `Int` so that every statement is exact.

* `clipTotal_eq_zero_iff`: the clipping term is zero exactly when no vertex is outside.
* `objective_eq_zero_iff`: with `λ > 0`, the objective is zero exactly when the foot is clear and the move is zero.
* `clear_smaller_move_wins`: among moves that clear the foot, the one with the smaller squared move has the lower objective.
* `clear_beats_clipping_at_same_move`: at the same move, a clear foot never scores worse than a clipping one.
-/
namespace Drape.ShoeFit

/-- Penalty of one vertex: its depth squared when it is outside (`d > 0`), zero otherwise. -/
def clipCost (d : Int) : Nat := if 0 < d then (d * d).toNat else 0

/-- The clipping term: the sum over the foot vertices. -/
def clipTotal (ds : List Int) : Nat := (ds.map clipCost).sum

/-- The squared size of a move (translations and rotations are one vector of six). -/
def moveCost (x : List Int) : Nat := (x.map fun v => (v * v).toNat).sum

/-- The objective: the clipping term plus `lam` times the squared move. -/
def objective (ds x : List Int) (lam : Nat) : Nat := clipTotal ds + lam * moveCost x

theorem clipCost_eq_zero_iff (d : Int) : clipCost d = 0 ↔ d ≤ 0 := by
  unfold clipCost
  by_cases h : 0 < d
  · simp only [h, ↓reduceIte]
    constructor
    · intro hz
      have : 0 < d * d := Int.mul_pos h h
      omega
    · intro hle; omega
  · simp only [h, ↓reduceIte]
    exact ⟨fun _ => by omega, fun _ => trivial⟩

theorem clipTotal_eq_zero_iff (ds : List Int) : clipTotal ds = 0 ↔ ∀ d ∈ ds, d ≤ 0 := by
  induction ds with
  | nil => simp [clipTotal]
  | cons a t ih =>
    have h : clipTotal (a :: t) = clipCost a + clipTotal t := by simp [clipTotal]
    rw [h]
    constructor
    · intro hz
      have h1 : clipCost a = 0 := by omega
      have h2 : clipTotal t = 0 := by omega
      intro d hd
      rcases List.mem_cons.mp hd with rfl | hd'
      · exact (clipCost_eq_zero_iff _).mp h1
      · exact ih.mp h2 d hd'
    · intro hall
      have h1 : clipCost a = 0 := (clipCost_eq_zero_iff a).mpr (hall a (List.mem_cons_self))
      have h2 : clipTotal t = 0 := ih.mpr fun d hd => hall d (List.mem_cons_of_mem a hd)
      omega

theorem moveCost_eq_zero_iff (x : List Int) : moveCost x = 0 ↔ ∀ v ∈ x, v = 0 := by
  induction x with
  | nil => simp [moveCost]
  | cons a t ih =>
    have h : moveCost (a :: t) = (a * a).toNat + moveCost t := by simp [moveCost]
    rw [h]
    constructor
    · intro hz
      have h1 : (a * a).toNat = 0 := by omega
      have h2 : moveCost t = 0 := by omega
      intro v hv
      rcases List.mem_cons.mp hv with rfl | hv'
      · by_cases h0 : v = 0
        · exact h0
        · exfalso
          have : 0 < v * v := by
            rcases Int.lt_trichotomy v 0 with hlt | heq | hgt
            · exact Int.mul_pos_of_neg_of_neg hlt hlt
            · exact absurd heq h0
            · exact Int.mul_pos hgt hgt
          omega
      · exact ih.mp h2 v hv'
    · intro hall
      have ha : a = 0 := hall a (List.mem_cons_self)
      have h2 : moveCost t = 0 := ih.mpr fun v hv => hall v (List.mem_cons_of_mem a hv)
      subst ha
      simpa using h2

/-- With `lam > 0` the objective is zero exactly when the foot is clear and the shoe has not moved. -/
theorem objective_eq_zero_iff (ds x : List Int) (lam : Nat) (hl : 0 < lam) :
    objective ds x lam = 0 ↔ (∀ d ∈ ds, d ≤ 0) ∧ ∀ v ∈ x, v = 0 := by
  unfold objective
  constructor
  · intro hz
    have h1 : clipTotal ds = 0 := by omega
    have h2 : lam * moveCost x = 0 := by omega
    have h3 : moveCost x = 0 := by
      rcases Nat.mul_eq_zero.mp h2 with h | h
      · omega
      · exact h
    exact ⟨(clipTotal_eq_zero_iff ds).mp h1, (moveCost_eq_zero_iff x).mp h3⟩
  · rintro ⟨h1, h2⟩
    have a : clipTotal ds = 0 := (clipTotal_eq_zero_iff ds).mpr h1
    have b : moveCost x = 0 := (moveCost_eq_zero_iff x).mpr h2
    rw [a, b]; simp

/-- Among moves that clear the foot, the smaller squared move has the lower objective: the fit picks the smallest clearing move. -/
theorem clear_smaller_move_wins (ds1 ds2 x1 x2 : List Int) (lam : Nat)
    (h1 : ∀ d ∈ ds1, d ≤ 0) (h2 : ∀ d ∈ ds2, d ≤ 0) (hm : moveCost x1 ≤ moveCost x2) :
    objective ds1 x1 lam ≤ objective ds2 x2 lam := by
  have a : clipTotal ds1 = 0 := (clipTotal_eq_zero_iff ds1).mpr h1
  have b : clipTotal ds2 = 0 := (clipTotal_eq_zero_iff ds2).mpr h2
  unfold objective
  rw [a, b]
  exact Nat.add_le_add_left (Nat.mul_le_mul_left lam hm) 0

/-- At the same move, a foot that is clear never scores worse than one that clips. -/
theorem clear_beats_clipping_at_same_move (ds1 ds2 x : List Int) (lam : Nat)
    (h1 : ∀ d ∈ ds1, d ≤ 0) :
    objective ds1 x lam ≤ objective ds2 x lam := by
  have a : clipTotal ds1 = 0 := (clipTotal_eq_zero_iff ds1).mpr h1
  unfold objective
  omega

end Drape.ShoeFit
