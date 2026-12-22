#include "probe.h"

gboolean ff_policy_accepts(const FfPolicy *policy, const AVInputFormat *format,
			   enum AVCodecID codec)
{
	return policy && policy->accepts && format && policy->accepts(format, codec);
}
