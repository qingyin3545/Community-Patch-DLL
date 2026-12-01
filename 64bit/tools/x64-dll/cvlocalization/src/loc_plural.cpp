// Written clean-room from the published headers and a behavioural specification; no decompiled or disassembled code was used (D332).
//
// The plural rules 1..16 of the languages table's PluralRule column (SPEC 5.4). `n % m` is the C remainder, so
// negative numbers mostly fall to the later cases, as the specification's measurements show.
#include "loc_internal.h"

namespace Localization
{
namespace Impl
{
namespace
{
class PluralRule : public IPluralityRule
{
public:
	explicit PluralRule(int k) : m_k(k) {}

	virtual unsigned int GetMaxPluralForms() const
	{
		static const unsigned int kMax[17] = {0, 1, 2, 2, 3, 3, 3, 3, 3, 3, 3, 4, 5, 6, 4, 3, 2};
		return kMax[m_k];
	}

	virtual unsigned int GetPluralForm(int n) const
	{
		const int m10 = n % 10;
		const int m100 = n % 100;
		switch (m_k)
		{
		case 1:
			return 1;
		case 2:
			return n == 1 ? 1 : 2;
		case 3:
			return (n == 0 || n == 1) ? 1 : 2;
		case 4:
			if (n == 0)
				return 1;
			if (m10 == 1 && n != 11)
				return 2;
			return 3;
		case 5:
			if (n == 1)
				return 1;
			if (n == 2)
				return 2;
			return 3;
		case 6:
			if (n == 1)
				return 1;
			if (n == 0 || m100 <= 19)
				return 2;
			return 3;
		case 7:
			if (m10 == 1)
				return 1;
			if (m10 == 0)
				return 2;
			return 3;
		case 8:
			if (m10 == 1)
				return n == 11 ? 3 : 1;
			if (m10 >= 2 && m10 <= 4 && !(n >= 12 && n <= 14))
				return 2;
			return 3;
		case 9:
			if (n == 1)
				return 1;
			if (n >= 2 && n <= 4)
				return 2;
			return 3;
		case 10:
			if (n == 1)
				return 1;
			if (m10 >= 2 && m10 <= 4 && !(n >= 12 && n <= 14))
				return 2;
			return 3;
		case 11:
			if (m10 == 1)
				return 1;
			if (m10 == 2)
				return 2;
			if (m10 == 3 || m10 == 4)
				return 3;
			return 4;
		case 12:
			if (n == 1)
				return 1;
			if (n == 2)
				return 2;
			if (n >= 3 && n <= 6)
				return 3;
			if (n >= 7 && n <= 10)
				return 4;
			return 5;
		case 13:
			if (n == 1)
				return 1;
			if (n == 2)
				return 2;
			if (m100 >= 3 && m100 <= 10)
				return 3;
			if (m100 >= 11 && m100 <= 99)
				return 4;
			if (n != 0)
				return 5;
			return 6;
		case 14:
			if (n == 1)
				return 1;
			if (n == 0 || m100 <= 10)
				return 2;
			if (m100 >= 11 && m100 <= 19)
				return 3;
			return 4;
		case 15:
			if (m10 == 1)
				return 1;
			if (m10 == 2)
				return 2;
			return 3;
		case 16:
			return (m10 == 1 && n != 11) ? 1 : 2;
		default:
			return 0;
		}
	}

private:
	int m_k;
};
}  // namespace

IPluralityRule* CreatePluralRule(int k)
{
	if (k < 1 || k > 16)
		return NULL;
	return new PluralRule(k);
}
}  // namespace Impl
}  // namespace Localization
