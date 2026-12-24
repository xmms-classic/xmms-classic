#include "vcedit.h"
#include "../replaygain-tags.h"

#include <glib.h>
#include <string.h>

static int _comment_key_matches(const char *comment, const char *tag,
		size_t tag_len)
{
	const char *eq = strchr(comment, '=');
	size_t key_len = eq ? (size_t)(eq - comment) : strlen(comment);

	return key_len == tag_len &&
		!g_ascii_strncasecmp(comment, tag, tag_len);
}

int vcedit_set_comment(vorbis_comment *vc, const char *tag,
		const char *value)
{
	if (!vc || !tag || !*tag || strchr(tag, '='))
		return 0;
	size_t tag_len = strlen(tag);
	int remove = !value || !*value;
	int replaced = 0;
	GPtrArray *kept = g_ptr_array_new_with_free_func(g_free);

	if (vc->user_comments)
	{
		for (int i = 0; i < vc->comments; i++)
		{
			const char *comment = vc->user_comments[i];

			if (!comment)
				continue;
			if (_comment_key_matches(comment, tag, tag_len))
			{
				if (!remove && !replaced)
				{
					g_ptr_array_add(kept,
						g_strdup_printf("%s=%s", tag, value));
					replaced = 1;
				}
			}
			else
				g_ptr_array_add(kept, g_strdup(comment));
		}
	}
	if (!remove && !replaced)
		g_ptr_array_add(kept, g_strdup_printf("%s=%s", tag, value));
	char *vendor = vc->vendor ? g_strdup(vc->vendor) : NULL;

	vorbis_comment_clear(vc);
	vorbis_comment_init(vc);
	vc->vendor = vendor;
	for (guint i = 0; i < kept->len; i++)
		vorbis_comment_add(vc, g_ptr_array_index(kept, i));
	g_ptr_array_free(kept, TRUE);
	return 1;
}

int vcedit_remove_comment(vorbis_comment *vc, const char *tag)
{
	return vcedit_set_comment(vc, tag, NULL);
}

void vcedit_remove_all_comments(vorbis_comment *vc)
{
	if (!vc)
		return;
	vorbis_comment_clear(vc);
	vorbis_comment_init(vc);
}

int vcedit_gain_valid(const char *value)
{
	return replaygain_parse_gain(value, NULL);
}

int vcedit_peak_valid(const char *value)
{
	return replaygain_parse_peak(value, NULL);
}

