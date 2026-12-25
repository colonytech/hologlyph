import glean.speak
open glean

/-! closed-world 4-limb Generalized Feistel bijection over (Z / 10^18 Z)^4 for hologlyph.
    written once and forward: biject256 matches h4d_biject256_fwd, and
    compiler-generated biject256_back matches h4d_biject256_inv bit-for-bit. -/

world h4d_feistel closed where
  registers
    l0[k < 1] : i64
    l1[k < 1] : i64
    l2[k < 1] : i64
    l3[k < 1] : i64
    c[k]      : u64 lent
  fns
    sm1(x) = addl(x, -7046029254386353131)
    sm2(x) = mull(x ^ shrl(x, 30), -4658895280553007687)
    sm3(x) = mull(x ^ shrl(x, 27), -7723592293110705685)
    mix64(x) = sm3(sm2(sm1(x))) ^ shrl(sm3(sm2(sm1(x))), 31)
    umod1e18(x) = x >= 0 ? x % 1000000000000000000 : (((x & 9223372036854775807) % 1000000000000000000) + 223372036854775808) % 1000000000000000000
    r0_delta(b, d, e) = umod1e18(mix64(b ^ d ^ e ^ 5202858448144782670))
    r1_delta(a, d, e) = umod1e18(mix64(a ^ d ^ e ^ 5202858452439749966))
    r2_delta(a, b, e) = umod1e18(mix64(a ^ b ^ e ^ 5202858456734717262))
    r3_delta(a, b, d) = umod1e18(mix64(a ^ b ^ d ^ 5202858461029684558))

/-- 4-round reversible Feistel over (Z / 10^18 Z)^4 -/
law biject256() of h4d_feistel {
  borrow c[1] {
    let d0 = r0_delta(l1[0], l2[0], l3[0])
    c[0] ^= (l0[0] + d0 >= 1000000000000000000) ? 1 : 0
    l0[0] += d0
    when c[0] == 1 { l0[0] -= 1000000000000000000 }
    c[0] ^= (l0[0] < d0) ? 1 : 0
  }
  borrow c[1] {
    let d1 = r1_delta(l0[0], l2[0], l3[0])
    c[0] ^= (l1[0] + d1 >= 1000000000000000000) ? 1 : 0
    l1[0] += d1
    when c[0] == 1 { l1[0] -= 1000000000000000000 }
    c[0] ^= (l1[0] < d1) ? 1 : 0
  }
  borrow c[1] {
    let d2 = r2_delta(l0[0], l1[0], l3[0])
    c[0] ^= (l2[0] + d2 >= 1000000000000000000) ? 1 : 0
    l2[0] += d2
    when c[0] == 1 { l2[0] -= 1000000000000000000 }
    c[0] ^= (l2[0] < d2) ? 1 : 0
  }
  borrow c[1] {
    let d3 = r3_delta(l0[0], l1[0], l2[0])
    c[0] ^= (l3[0] + d3 >= 1000000000000000000) ? 1 : 0
    l3[0] += d3
    when c[0] == 1 { l3[0] -= 1000000000000000000 }
    c[0] ^= (l3[0] < d3) ? 1 : 0
  }
}

def main : IO Unit := speak "" h4d_feistel [biject256.c]
