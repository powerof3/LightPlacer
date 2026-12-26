#pragma once

// for visting variants
template <class... Ts>
struct overload : Ts...
{
	using Ts::operator()...;
};

template <class K, class D, class H = boost::hash<K>, class KEqual = std::equal_to<K>>
using FlatMap = boost::unordered_flat_map<K, D, H, KEqual>;

template <class K, class H = boost::hash<K>, class KEqual = std::equal_to<K>>
using FlatSet = boost::unordered_flat_set<K, H, KEqual>;

template <class K, class D, class H = boost::hash<K>, class KEqual = std::equal_to<K>>
using ConcurrentMap = boost::concurrent_node_map<K, D, H, KEqual>;

template <class K, class H = boost::hash<K>, class KEqual = std::equal_to<K>>
using ConcurrentSet = boost::concurrent_node_set<K, H, KEqual>;

struct string_hash
{
	using is_transparent = void;  // enable heterogeneous overloads

	std::size_t operator()(std::string_view str) const
	{
		std::size_t seed = 0;
		for (auto it = str.begin(); it != str.end(); ++it) {
			boost::hash_combine(seed, std::tolower(*it));
		}
		return seed;
	}
};

struct string_cmp
{
	using is_transparent = void;  // enable heterogeneous overloads

	bool operator()(const std::string& str1, const std::string& str2) const
	{
		return REX::STR::IEQUALS(str1, str2);
	}
	bool operator()(std::string_view str1, std::string_view str2) const
	{
		return REX::STR::IEQUALS(str1, str2);
	}
};

template <class D>
using StringMap = FlatMap<std::string, D, string_hash, string_cmp>;
using StringSet = FlatSet<std::string, string_hash, string_cmp>;

template <class D>
using ConcurrentStringMap = ConcurrentMap<std::string, D, string_hash, string_cmp>;
using ConcurrentStringSet = ConcurrentSet<std::string, string_hash, string_cmp>;

template <class T>
struct NiPointer_Hash
{
	using is_transparent = void;  // enable heterogeneous overloads

	std::size_t operator()(T* ptr) const
	{
		return boost::hash<T*>()(ptr);
	}
	std::size_t operator()(const RE::NiPointer<T>& ptr) const
	{
		return boost::hash<T*>()(ptr.get());
	}
};

template <class T>
struct NiPointer_Cmp
{
	using is_transparent = void;  // enable heterogeneous overloads

	bool operator()(T* lhs, const RE::NiPointer<T>& rhs) const
	{
		return lhs == rhs.get();
	}
	bool operator()(const RE::NiPointer<T>& lhs, const RE::NiPointer<T>& rhs) const
	{
		return lhs == rhs;
	}
	bool operator()(const RE::NiPointer<T>& lhs, T* rhs) const
	{
		return lhs.get() == rhs;
	}
};

template <class K, class D>
using ConcurrentNiPtrMap = ConcurrentMap<RE::NiPointer<K>, D, NiPointer_Hash<K>, NiPointer_Cmp<K>>;

namespace stl
{
	template <typename T, typename... Keys>
	bool contains(const FlatSet<T>& set, Keys... keys)
	{
		return (... || (set.contains(keys)));
	}

	// path::string() throws when the system's code page lacks a character of the name
	inline std::string path_to_utf8(const std::filesystem::path& path)
	{
		const auto name = path.u8string();
		return { name.begin(), name.end() };
	}
}
