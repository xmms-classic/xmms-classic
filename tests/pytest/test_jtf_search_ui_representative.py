"""Jump-to-file representative search UI scenario (xmms-classic-tzkp.3.7).

Covers the representative 1,000-entry registration of the retired native
scenario: typing "needle" narrows to three matches,
remote adding five matching tracks updates the result count to eight, and
selecting the second entry moves the playlist to position 102.

TAP paths: /jtf/search/ui/representative/search/latest/sort/activate.
"""
from jtf_search_ui import run_search

JTF_REPRESENTATIVE_ENTRIES = 1000


def test_search_latest_sort_activate(tmp_path):
    run_search(tmp_path, JTF_REPRESENTATIVE_ENTRIES)
