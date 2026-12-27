#pragma once
#include <cstdint>
#include <cstring>
#include <string>

// An installer that also brings a practice plan: the normal installer, then the
// .fpc file, its size in 8 bytes, and these 8 letters.
namespace PlanSetup {
	constexpr char Mark[] = "FPCSETUP";
	constexpr std::size_t Tail = 16;
	constexpr std::uint64_t MaxPlan = 64ull * 1024 * 1024;

	// How many bytes the plan has, 0 if there is none.
	inline std::size_t PlanSize(const std::string& exe) {
		if (exe.size() <= Tail || std::memcmp(exe.data() + exe.size() - 8, Mark, 8) != 0) {
			return 0;
		}
		std::uint64_t size = 0;
		std::memcpy(&size, exe.data() + exe.size() - Tail, 8);
		return size > MaxPlan || size > exe.size() - Tail ? 0 : static_cast<std::size_t>(size);
	}
	inline std::string Plan(const std::string& exe) {
		const std::size_t size = PlanSize(exe);
		return size == 0 ? "" : exe.substr(exe.size() - Tail - size, size);
	}
	inline std::string Without(const std::string& exe) {
		const std::size_t size = PlanSize(exe);
		return size == 0 ? exe : exe.substr(0, exe.size() - Tail - size);
	}
	inline std::string With(const std::string& exe, const std::string& plan) {
		const std::uint64_t size = plan.size();
		std::string out = Without(exe) + plan;
		out.append(reinterpret_cast<const char*>(&size), 8);
		return out.append(Mark, 8);
	}
}
