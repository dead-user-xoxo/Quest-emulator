// Fault-contained atomics shared by the Win32 and Linux platform layers: x86-64
// (include after defining QUESTEMULATOR_A0..QUESTEMULATOR_A3 as the first four integer
// argument registers of the host ABI, AT&T names, e.g. "%rcx") and AArch64
// (AAPCS64, below).
//
// Every routine is a frameless leaf whose only access to the target object is
// one instruction. x86 faults are precise, so a fault leaves memory and the
// caller's `old` untouched; the platform fault handler moves RIP from anywhere
// in [questemulator_guarded_begin, questemulator_guarded_fault) to questemulator_guarded_fault, which returns
// false through the return address still on top of the stack.
//
//   bool questemulator_guarded_add<N>(void* p, uint64_t value, uint64_t* old);     lock xadd
//   bool questemulator_guarded_xchg<N>(void* p, uint64_t value, uint64_t* old);    xchg (implicitly locked)
//   bool questemulator_guarded_cas<N>(void* p, uint64_t expected, uint64_t desired, uint64_t* old);
//   bool questemulator_guarded_load32(const void* p, uint32_t* out);
//   bool questemulator_guarded_read(void* dst, const void* src, size_t n);       one load for n = 1, 2, 4, 8
// LOCK CMPXCHG leaves memory unchanged when the comparison fails (Intel SDM
// Vol. 2A CMPXCHG); RAX then holds the current value, so `old` is correct in
// both cases. r11 is volatile in both the Microsoft x64 and System V ABIs.
#if defined(__aarch64__)
// AArch64: exclusive load/store loops (every ARMv8 core has them). Faults are
// precise: a faulting LDAXR or STLXR stores nothing, and `old` is written only
// after the store succeeded. A CAS whose comparison fails stores the value it
// read back, so it needs write access exactly as x86's LOCK CMPXCHG does.
// x9-x11 are temporaries in AAPCS64.
#define QUESTEMULATOR_GUARDED_A64_RMW(name, ldx, stx, reg, op) \
  ".globl " name "\n" name ":\n1:\n  " ldx " " reg "9, [x0]\n  " op "\n  " stx " w11, " reg "10, [x0]\n" \
  "  cbnz w11, 1b\n  str x9, [x2]\n  mov w0, #1\n  ret\n"
#define QUESTEMULATOR_GUARDED_A64_CAS(name, ldx, stx, reg, cmp) \
  ".globl " name "\n" name ":\n1:\n  " ldx " " reg "9, [x0]\n  " cmp "\n  csel x10, x2, x9, eq\n" \
  "  " stx " w11, " reg "10, [x0]\n  cbnz w11, 1b\n  str x9, [x3]\n  mov w0, #1\n  ret\n"
asm(".text\n.p2align 4\n.globl questemulator_guarded_begin\nquestemulator_guarded_begin:\n"
    QUESTEMULATOR_GUARDED_A64_RMW("questemulator_guarded_add1", "ldaxrb", "stlxrb", "w", "add w10, w9, w1")
    QUESTEMULATOR_GUARDED_A64_RMW("questemulator_guarded_add2", "ldaxrh", "stlxrh", "w", "add w10, w9, w1")
    QUESTEMULATOR_GUARDED_A64_RMW("questemulator_guarded_add4", "ldaxr", "stlxr", "w", "add w10, w9, w1")
    QUESTEMULATOR_GUARDED_A64_RMW("questemulator_guarded_add8", "ldaxr", "stlxr", "x", "add x10, x9, x1")
    QUESTEMULATOR_GUARDED_A64_RMW("questemulator_guarded_xchg1", "ldaxrb", "stlxrb", "w", "mov w10, w1")
    QUESTEMULATOR_GUARDED_A64_RMW("questemulator_guarded_xchg2", "ldaxrh", "stlxrh", "w", "mov w10, w1")
    QUESTEMULATOR_GUARDED_A64_RMW("questemulator_guarded_xchg4", "ldaxr", "stlxr", "w", "mov w10, w1")
    QUESTEMULATOR_GUARDED_A64_RMW("questemulator_guarded_xchg8", "ldaxr", "stlxr", "x", "mov x10, x1")
    QUESTEMULATOR_GUARDED_A64_CAS("questemulator_guarded_cas1", "ldaxrb", "stlxrb", "w", "cmp x9, x1")
    QUESTEMULATOR_GUARDED_A64_CAS("questemulator_guarded_cas2", "ldaxrh", "stlxrh", "w", "cmp x9, x1")
    QUESTEMULATOR_GUARDED_A64_CAS("questemulator_guarded_cas4", "ldaxr", "stlxr", "w", "cmp x9, x1")
    QUESTEMULATOR_GUARDED_A64_CAS("questemulator_guarded_cas8", "ldaxr", "stlxr", "x", "cmp x9, x1")
    ".globl questemulator_guarded_load32\nquestemulator_guarded_load32:\n  ldr w9, [x0]\n  str w9, [x1]\n  mov w0, #1\n  ret\n"
    // questemulator_guarded_read(dst, src, n): as on x86-64, eight-byte words, then
    // bytes; a 1, 2, 4 or 8-byte read is one load of that width.
    ".globl questemulator_guarded_read\nquestemulator_guarded_read:\n"
    "  cmp x2, #4\n  b.eq 5f\n  cmp x2, #2\n  b.eq 6f\n  cmp x2, #8\n  b.lo 2f\n"
    "1:\n  ldr x9, [x1], #8\n  str x9, [x0], #8\n  sub x2, x2, #8\n  cmp x2, #8\n  b.hs 1b\n"
    "2:\n  cbz x2, 4f\n"
    "3:\n  ldrb w9, [x1], #1\n  strb w9, [x0], #1\n  subs x2, x2, #1\n  b.ne 3b\n"
    "4:\n  mov w0, #1\n  ret\n"
    "5:\n  ldr w9, [x1]\n  str w9, [x0]\n  b 4b\n"
    "6:\n  ldrh w9, [x1]\n  strh w9, [x0]\n  b 4b\n"
    ".globl questemulator_guarded_fault\nquestemulator_guarded_fault:\n  mov w0, #0\n  ret\n");
#undef QUESTEMULATOR_GUARDED_A64_CAS
#undef QUESTEMULATOR_GUARDED_A64_RMW
#else
#define QUESTEMULATOR_GUARDED_OP(name, body, widen, out) \
  ".globl " name "\n" name ":\n" body "\n" widen "\n  movq %rax, (" out ")\n  movl $1, %eax\n  ret\n"
#define QUESTEMULATOR_GUARDED_RMW(name, insn, reg, widen) \
  QUESTEMULATOR_GUARDED_OP(name, "  movq " QUESTEMULATOR_A1 ", %rax\n  " insn " " reg ", (" QUESTEMULATOR_A0 ")", widen, QUESTEMULATOR_A2)
#define QUESTEMULATOR_GUARDED_CAS(name, insn, reg, widen) \
  QUESTEMULATOR_GUARDED_OP(name, "  movq " QUESTEMULATOR_A2 ", %r11\n  movq " QUESTEMULATOR_A1 ", %rax\n  lock " insn " " reg ", (" QUESTEMULATOR_A0 ")", widen, QUESTEMULATOR_A3)

asm(".text\n.p2align 4\n.globl questemulator_guarded_begin\nquestemulator_guarded_begin:\n"
    QUESTEMULATOR_GUARDED_RMW("questemulator_guarded_add1", "lock xaddb", "%al", "  movzbl %al, %eax")
    QUESTEMULATOR_GUARDED_RMW("questemulator_guarded_add2", "lock xaddw", "%ax", "  movzwl %ax, %eax")
    QUESTEMULATOR_GUARDED_RMW("questemulator_guarded_add4", "lock xaddl", "%eax", "  movl %eax, %eax")
    QUESTEMULATOR_GUARDED_RMW("questemulator_guarded_add8", "lock xaddq", "%rax", "")
    QUESTEMULATOR_GUARDED_RMW("questemulator_guarded_xchg1", "xchgb", "%al", "  movzbl %al, %eax")
    QUESTEMULATOR_GUARDED_RMW("questemulator_guarded_xchg2", "xchgw", "%ax", "  movzwl %ax, %eax")
    QUESTEMULATOR_GUARDED_RMW("questemulator_guarded_xchg4", "xchgl", "%eax", "  movl %eax, %eax")
    QUESTEMULATOR_GUARDED_RMW("questemulator_guarded_xchg8", "xchgq", "%rax", "")
    QUESTEMULATOR_GUARDED_CAS("questemulator_guarded_cas1", "cmpxchgb", "%r11b", "  movzbl %al, %eax")
    QUESTEMULATOR_GUARDED_CAS("questemulator_guarded_cas2", "cmpxchgw", "%r11w", "  movzwl %ax, %eax")
    QUESTEMULATOR_GUARDED_CAS("questemulator_guarded_cas4", "cmpxchgl", "%r11d", "  movl %eax, %eax")
    QUESTEMULATOR_GUARDED_CAS("questemulator_guarded_cas8", "cmpxchgq", "%r11", "")
    ".globl questemulator_guarded_load32\nquestemulator_guarded_load32:\n  movl (" QUESTEMULATOR_A0 "), %eax\n  movl %eax, (" QUESTEMULATOR_A1 ")\n"
    "  movl $1, %eax\n  ret\n"
    // questemulator_guarded_read(dst, src, n): eight-byte words, then bytes; never reads
    // outside [src, src + n). Uses only argument registers and rax. A 1, 2, 4
    // or 8-byte read is one load of that width, so a naturally aligned guest
    // access through a JIT callback stays single-copy atomic (ARMv8 B2.2.1).
    ".globl questemulator_guarded_read\nquestemulator_guarded_read:\n"
    "  cmpq $4, " QUESTEMULATOR_A2 "\n  je 5f\n  cmpq $2, " QUESTEMULATOR_A2 "\n  je 6f\n"
    "  cmpq $8, " QUESTEMULATOR_A2 "\n  jb 2f\n"
    "1:\n  movq (" QUESTEMULATOR_A1 "), %rax\n  movq %rax, (" QUESTEMULATOR_A0 ")\n  addq $8, " QUESTEMULATOR_A1 "\n  addq $8, " QUESTEMULATOR_A0 "\n"
    "  subq $8, " QUESTEMULATOR_A2 "\n  cmpq $8, " QUESTEMULATOR_A2 "\n  jae 1b\n"
    "2:\n  testq " QUESTEMULATOR_A2 ", " QUESTEMULATOR_A2 "\n  jz 4f\n"
    "3:\n  movb (" QUESTEMULATOR_A1 "), %al\n  movb %al, (" QUESTEMULATOR_A0 ")\n  incq " QUESTEMULATOR_A1 "\n  incq " QUESTEMULATOR_A0 "\n"
    "  decq " QUESTEMULATOR_A2 "\n  jnz 3b\n"
    "4:\n  movl $1, %eax\n  ret\n"
    "5:\n  movl (" QUESTEMULATOR_A1 "), %eax\n  movl %eax, (" QUESTEMULATOR_A0 ")\n  jmp 4b\n"
    "6:\n  movw (" QUESTEMULATOR_A1 "), %ax\n  movw %ax, (" QUESTEMULATOR_A0 ")\n  jmp 4b\n"
    ".globl questemulator_guarded_fault\nquestemulator_guarded_fault:\n  xorl %eax, %eax\n  ret\n");
#undef QUESTEMULATOR_GUARDED_CAS
#undef QUESTEMULATOR_GUARDED_RMW
#undef QUESTEMULATOR_GUARDED_OP
#endif

extern "C" {
extern const char questemulator_guarded_begin[], questemulator_guarded_fault[];
bool questemulator_guarded_add1(void*, std::uint64_t, std::uint64_t*);
bool questemulator_guarded_add2(void*, std::uint64_t, std::uint64_t*);
bool questemulator_guarded_add4(void*, std::uint64_t, std::uint64_t*);
bool questemulator_guarded_add8(void*, std::uint64_t, std::uint64_t*);
bool questemulator_guarded_xchg1(void*, std::uint64_t, std::uint64_t*);
bool questemulator_guarded_xchg2(void*, std::uint64_t, std::uint64_t*);
bool questemulator_guarded_xchg4(void*, std::uint64_t, std::uint64_t*);
bool questemulator_guarded_xchg8(void*, std::uint64_t, std::uint64_t*);
bool questemulator_guarded_cas1(void*, std::uint64_t, std::uint64_t, std::uint64_t*);
bool questemulator_guarded_cas2(void*, std::uint64_t, std::uint64_t, std::uint64_t*);
bool questemulator_guarded_cas4(void*, std::uint64_t, std::uint64_t, std::uint64_t*);
bool questemulator_guarded_cas8(void*, std::uint64_t, std::uint64_t, std::uint64_t*);
bool questemulator_guarded_load32(const void*, std::uint32_t*);
bool questemulator_guarded_read(void*, const void*, std::size_t);
}

namespace questemulator::platform {
namespace {
bool guarded_ip(std::uintptr_t ip) {
  return ip >= reinterpret_cast<std::uintptr_t>(questemulator_guarded_begin) && ip < reinterpret_cast<std::uintptr_t>(questemulator_guarded_fault);
}
bool guarded_access_ready();  // the platform fault handler is installed
}
bool atomic_rmw(GuestAddr address, unsigned size, AtomicRmw op, std::uint64_t value,
                std::uint64_t desired, std::uint64_t& old) {
  if ((size != 1 && size != 2 && size != 4 && size != 8) || (address & (size - 1)) || !guarded_access_ready())
    return false;
  using Rmw = bool (*)(void*, std::uint64_t, std::uint64_t*);
  using Cas = bool (*)(void*, std::uint64_t, std::uint64_t, std::uint64_t*);
  static constexpr Rmw add[]{questemulator_guarded_add1, questemulator_guarded_add2, questemulator_guarded_add4, questemulator_guarded_add8};
  static constexpr Rmw exchange[]{questemulator_guarded_xchg1, questemulator_guarded_xchg2, questemulator_guarded_xchg4, questemulator_guarded_xchg8};
  static constexpr Cas cas[]{questemulator_guarded_cas1, questemulator_guarded_cas2, questemulator_guarded_cas4, questemulator_guarded_cas8};
  const auto index = size == 1 ? 0 : size == 2 ? 1 : size == 4 ? 2 : 3;
  const auto mask = size == 8 ? ~0ull : (1ull << (size * 8)) - 1;
  auto* target = g2h(address);
  switch (op) {
    case AtomicRmw::add: return add[index](target, value & mask, &old);
    case AtomicRmw::exchange: return exchange[index](target, value & mask, &old);
    case AtomicRmw::compare_exchange: return cas[index](target, value & mask, desired & mask, &old);
  }
  return false;
}
bool guarded_load32(GuestAddr address, std::uint32_t& value) {
  return !(address & 3) && guarded_access_ready() && questemulator_guarded_load32(g2h(address), &value);
}
bool guarded_store(GuestAddr address, const void* data, std::size_t size) {
  return address + size >= address && guarded_access_ready() && questemulator_guarded_read(g2h(address), data, size);
}
namespace {
// A copy that reports a fault on any source byte as false, like the process
// memory system calls, without entering the kernel when it succeeds.
[[maybe_unused]] bool guarded_read(GuestAddr address, void* out, std::size_t size) {
  return address + size >= address && guarded_access_ready() && questemulator_guarded_read(out, g2h(address), size);
}
}
}  // namespace questemulator::platform
