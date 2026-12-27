#pragma once
#include <array>

typedef std::array<double, 11> Values;   // значения по подклассам ПС

struct CriterionData   { const wchar_t* code; const wchar_t* name; int factor; Values base; };
struct CriterionWeight { const wchar_t* code; int phases; Values weight; };
struct MetricData      { const wchar_t* criterion; const wchar_t* code; const wchar_t* name; };
struct MetricWeight    { const wchar_t* criterion; const wchar_t* code; int phases; Values weight; };
struct ElementData     { const wchar_t* code; const wchar_t* name; };
