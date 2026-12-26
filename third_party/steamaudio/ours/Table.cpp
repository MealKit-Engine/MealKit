// Stands in for Valve's hrtf.cpp, whose built-in table adds 5 MB to the program. MealKit always loads a SOFA file (IPL_HRTFTYPE_SOFA), so this is never
// read. IPL_HRTFTYPE_DEFAULT must not be used with this build.
namespace ipl {
typedef unsigned char byte_t;
}
extern ipl::byte_t gDefaultHrtfData[];
ipl::byte_t gDefaultHrtfData[] = {0};
