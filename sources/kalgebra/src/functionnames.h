#pragma once

#include <QStringList>

inline QStringList scalarFunctionNames()
{
    return QStringLiteral(
        "sqrt abs sin cos tan cot ln log log2 exp arcsin arccos arctan min max floor ceiling factorial sinh cosh tanh "
        "sec csc arccot gcd lcm sech csch coth arcsinh arccosh arctanh arcsec arccsc arcsech arccsch")
        .split(QLatin1Char(' '));
}
