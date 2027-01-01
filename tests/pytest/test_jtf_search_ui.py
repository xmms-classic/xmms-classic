"""Jump-to-file 100k search UI scenario (xmms-classic-tzkp.3.7).

Covers the former native scenario in its full 100,000-entry case set:
typing "needle" narrows to three matches, remote adding five matching
tracks updates the result count to eight, and selecting the second entry
moves the playlist to position 102.

TAP paths: /jtf/search/ui/search/100k/latest/sort/activate.
"""
from jtf_search_ui import run_search

JTF_ENTRIES = 100000


def test_search_100k_latest_sort_activate(tmp_path):
    run_search(tmp_path, JTF_ENTRIES)
