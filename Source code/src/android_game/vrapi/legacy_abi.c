// SPDX-License-Identifier: GPL-3.0-or-later
// Deliberately compiled as C. This DSO exports only the historical GNU ABI
// dependency of ARMv7 Oculus plugins. Quest Emulator itself links the NDK libc++
// runtime privately, keeping the two exception implementations separate.
