# The story of XMMS

*The history of the original player, and how its final release is kept alive by an unrelated project today.*

There was a time when a music collection on a Linux computer consisted of directories full of MP3 files and a few carefully assembled playlists. XMMS was particularly well suited to that arrangement. Open a playlist, press Play, and leave the player somewhere on the desktop. It took up remarkably little space.

The 2004 screenshot below is a good reminder of how little desktop space the player needed, even with the equalizer and playlist editor open. The appearance was borrowed from Winamp, but the software behind it had a history of its own. By 2004, XMMS had acquired a substantial collection of plugins and had already inspired other Linux audio projects.

![The original XMMS interface in 2004, with a blue spectrum analyzer, a ten-band equalizer and a playlist containing Wilco songs and CD audio tracks.](assets/images/classic.png)

*XMMS in 2004. Screenshot by ShadowDragon, originally uploaded on 23 June 2004. Reproduced unchanged from [Wikimedia Commons](https://commons.wikimedia.org/wiki/File:XMMS_(1).png) under the [GNU General Public License, version 2 or later](https://www.gnu.org/licenses/old-licenses/gpl-2.0.html). See also the project's [image credits](https://github.com/xmms-classic/xmms-classic/blob/main/docs/images/README.md).*

## 1997: X11Amp

By the late 1990s, MP3 made it increasingly practical to keep a music collection on a hard drive. Winamp was already popular on Windows. Peter and Mikael Alm developed a similar-looking MP3 player for the X Window System called X11Amp. The date of its creation can be inferred from the original XMMS team's announcement of its tenth anniversary on 15 November 2007: this places the project’s beginnings on or around 15 November 1997.[^prehistory][^news]

Some of the earliest surviving records of X11Amp concern its licensing. On 7 May 1998, Debian developer Ben Gertzfield announced his intention to package the player. Gertzfield reported that redistribution was permitted, but the source code was not available. The question of whether an older package could remain in Debian's archive was still being discussed in November.[^debian1998][^debian1998nov]

In August 1998, Yoo C. Chung's *Linux Sound Playing HOWTO* listed X11Amp as a beta MPEG audio player with a Winamp-like interface. Mikael Alm, Thomas Nilsson and Olle Hallnäs were named as maintainers.[^howto] The exact chronology of some of those early releases is difficult to reconstruct, and the project's later GPL licensing should not be assumed to have applied from the outset.

As for the resemblance to Winamp, the later XMMS README put it rather well: “We just borrowed the GUI! :)”[^readme] X11Amp had its own implementation; it was not a port of the Windows player.

## 1999: X11Amp becomes XMMS

On 10 June 1999, 4Front Technologies, the company behind the Open Sound System (OSS), announced its sponsorship of XMMS. The following day, Slashdot reported that X11Amp had been renamed XMMS (X MultiMedia System) and that version 0.9 final was available.[^sponsor][^slashdot] The project was growing beyond MP3 playback, with plugins providing support for additional formats, audio systems and other functions. The XMMS source distribution was eventually released under the GNU General Public License.[^readme]

The change of name caused some confusion. On 1 October, Debian contributor Kenneth Scharf reported that he could no longer find the X11Amp sources on Debian's FTP server. A reply explained where they had gone: he needed to look for XMMS instead.[^renameletter]

The developers were also receiving attention from the Linux press. On 26 August 1999, *Linux Weekly News* reported that LinuxPower had interviewed Peter Alm, Olle Hallnäs and Thomas Nilsson. Unfortunately, the interview itself has not been recovered for this article.[^linuxpower]

XMMS began appearing in the major distributions. Red Hat Linux 6.1 listed version 0.9.1 in its reference documentation, and version 1.2.2 can still be found in the original Red Hat Linux 7.0 package archive. Red Hat Linux 7.3 even included instructions for playing MP3 files with XMMS in its official getting-started guide.[^redhat61][^redhat70][^redhat73]

Slashdot covered the release of XMMS 1.0.0 on 28 January 2000. The comments accompanying the announcement are worth reading today. Some readers were interested in hardware-assisted MP3 decoding; others discussed whether software could automatically find music similar to what they were listening to.[^slashdot100] Much of the discussion concerned possibilities that were still new to desktop music players.

## XMMS in its heyday

The three main windows of XMMS could be moved independently or arranged together to resemble a small stereo system. There was no need to keep the playlist editor and equalizer open all the time. Many of the familiar controls fitted into the main player itself: playback, shuffle, repeat, seeking, volume and balance. The separate equalizer provided ten frequency bands and a preamp, playlists could be saved in M3U format, and the small display could show the spectrum of the audio being played.[^ljplugins][^readme]

By March 2004, XMMS had won the *Linux Journal* Readers' Choice award for favorite audio tool four years in succession.[^ljplugins] Together with the distribution documentation from the period, this gives us some idea of how firmly established the player was among Linux users. Reliable worldwide installation figures are much harder to come by.

### Winamp skins

XMMS might look like brushed-metal hi-fi equipment on one desktop and a science-fiction instrument panel on another. Much of this variety came from its ability to use classic Winamp skins, which gave Linux users access to artwork already being produced for the Windows player.

Skin support was already present before the XMMS rename: Debian’s May 1999 package changes for X11Amp 0.9b1.1 mention compressed skin archives.[^earlyskins] The XMMS 1.x README subsequently documented skin selection as a standard feature.[^readme]

Classic skins worked within a fixed layout of small graphical elements. Artists could change the appearance quite radically while the buttons remained in familiar places. The original XMMS even had an option to select a random skin at startup.[^readme] For anyone who had accumulated a sizeable collection of skins, there was no particular reason to settle on just one.

### The plugin ecosystem

Much of the work on XMMS was done outside the player core. The plugin interface provided five main categories of extension:[^readme][^architecture]

- **Input plugins** recognized and decoded media.
- **Output plugins** sent audio to a sound system or another destination.
- **Effect plugins** processed audio during playback.
- **Visualization plugins** generated graphics from the audio signal.
- **General plugins** provided other functions and integrations.

A new decoder could be distributed independently of the player. Available plugins covered MP3, Ogg Vorbis, WAV, CD audio and tracker formats, among others. Different output modules supported OSS, ALSA, EsounD and aRts, which was useful at a time when Linux distributions varied considerably in their audio configurations.[^redhat73][^ljplugins]

Dave Phillips's March 2004 article in *Linux Journal* describes some of the less obvious possibilities. There was an alternative graphic equalizer with up to 31 bands, a libsndfile-based input plugin, an MPlayer-based video plugin and a LADSPA host for applying audio effects in real time. An output plugin could write the decoded audio to a WAV file instead of sending it to the sound device.[^ljplugins]

The FreeBSD 5.3-RELEASE package archives from 2004 are another good place to look for evidence of this activity. Packages include additional audio format support (such as Musepack and libsndfile), utilities and visualizations such as XVS and Paranormal.[^freebsd]

### A remote control, spoken track titles and a webcam

In March 2002, a contributor writing under the name WWWWolf described their XMMS setup on Everything2, an early collaborative publishing website. They maintained a vast playlist and controlled XMMS from a multimedia keyboard and an infrared remote that had originally come with a television card. Their own InfoPipe plugin was used in conjunction with the Festival speech synthesizer to announce track titles aloud. Information about the currently playing song also appeared on their webcam page.[^infopipe]

The account is especially interesting because it comes from someone actually using these extensions at home, rather than from the developers' feature list. XMMS was one component in a setup that involved several other pieces of software and hardware.

The original project's FAQ directed developers to the `xmms-devel` mailing list, which was operated via Majordomo. An index preserved on the XMMS2 wiki lists discussions from 2005 and 2006 concerning IPv6, URL decoding, command-line behavior, playlists and remote status queries. The original messages were not recovered directly; the index does, however, document the subjects being discussed.[^xmmsfaq][^xmms1index]

### XMMS in the GStreamer IRC logs

Although the original XMMS IRC archives have proved difficult to locate, the player occasionally turns up in the surviving logs of other multimedia projects.

In a GStreamer development discussion from 2001, a participant known as `sienap` reported that XMMS used about nine megabytes of memory on their machine. They were puzzled by its apparently faster operation compared with the standalone mpg123 decoder, since XMMS used mpg123 code. Another participant, `wtay`, suggested that the XMMS developers had made extensive modifications to that code.[^gstperformance] The memory figure and speed comparison were informal observations from a single IRC discussion, not benchmark results.

In another conversation, GStreamer developers discussed the possibility of connecting XMMS to their framework through plugins. There was also interest in a future XMMS2 using GStreamer.[^gstplugins] This was an idea being discussed in 2001, not evidence of an integration in the later XMMS2 project.

## 2002–2005: XMMS2, Beep Media Player and Audacious

XMMS depended on GTK+ 1.x. By the early 2000s, Linux desktop applications were moving to GTK+ 2, and the player faced a particularly awkward migration. Its plugins ran in the same process as the player, could open their own GTK+ dialogs and relied on the C interfaces of the original application. Changing GTK versions was therefore a problem for plugin maintainers as well as for the developers of XMMS itself.[^architecture][^fsm]

### Beep Media Player and Audacious

Beep Media Player (BMP) began as a GTK+ 2 port of XMMS. The SourceForge archive contains early builds from November 2003. In 2005, BMP's developers turned their attention to a different player project, and development of the existing code continued under the name Audacious.[^bmp][^audacious]

Audacious retained the familiar skinned interface, but its internal architecture underwent extensive changes over the following years. GTK and Qt interfaces were also developed. The [Audacious history page](https://audacious-media-player.org/history) describes the relationship between the projects and makes the final XMMS and BMP source releases available for download.[^audacious]

### XMMS2

XMMS2 adopted a client-server architecture: a music playback service ran separately from the interface, with graphical and command-line clients able to control the same backend.[^xmms2about][^xmms2code] Despite the name, XMMS2 was a separate implementation, rather than a GTK+ upgrade of the three-window player.

According to the XMMS2 team's own retrospective chronology, Peter Alm and Tobias Rundström started discussing a new player during a dull day at work in late 2002. Initially they considered developing a reusable C++ library; the project split into a client and server in April 2003. The limitations of the original XMMS framework were among their reasons for starting a new project, as the archived XMMS2 README explains.[^xmms2ancient][^xmms2readme]

The XMMS2 community preserved some of its IRC humor on its wiki. One entry, dated 21 November 2006 and titled *XMMS2 prayer*, addressed the departed XMMS1, joked about its disappearance from Gentoo and asked for patches to XMMS2. By then the team had also begun holding regular IRC meetings, some of which survive in the form of minutes, agendas and transcripts.[^xmms2jokes][^xmms2meetings]

The joke about the demise of XMMS1 was slightly premature. There was still one release to come.

## 2007: The last release

More than three years passed after the release of XMMS 1.2.10. GTK+ 2 applications had become commonplace in the meantime, and several newer music players were available.

On 16 November 2007, the original XMMS team released version 1.2.11. The announcement called it “The '1211 days since last release' release.” XMMS had turned ten the day before.[^news][^changelog]

Among the changes were bug fixes and improvements to remote playlist-queue control. The GTK+ 1.x dependency remained, however, and 1.2.11 turned out to be the last release of the original upstream project.[^news][^audacious]

### The debate over removing XMMS from Linux distributions

By the time 1.2.11 arrived, distribution maintainers had already spent considerable time discussing what to do with XMMS. On 23 October 2006, Gentoo developer Diego Elio Pettenò published a blog post titled *My personal birthday present…*, announcing plans to remove the player from Portage. In his assessment it was unmaintained, there were alternatives available, and retaining old software imposed maintenance work that nobody was willing to take on.[^gentoo]

The corresponding Debian discussion began in earnest the following summer. A proposal circulated on 2 July 2007 reported 231 bugs in Debian’s bug tracking system, the dependency on GTK+ 1.2 and the lack of UTF-8 support. There was a complication: XMMS still had 11,029 reported installations in Debian's Popularity Contest (popcon), with plugin users excluded according to the proposal. It occupied position 1,069 in the snapshot, ahead of the alternatives listed in the proposal. Popcon was voluntary, so these figures describe the reporting population rather than all XMMS users.[^debianremove][^popcon]

On 8 July, Kapil Hari Paranjape suggested that Debian orphan the package rather than remove it immediately. He was concerned about the number of existing users and the lack of an obvious migration path for them and for plugin authors. Adam Cécile, Debian's Audacious maintainer, had pointed out earlier in the discussion that many plugins were already part of Audacious and that work had been done on adapting the crossfade plugin.[^kapil][^popcon]

Some contributors were simply satisfied with the player they already had. Lionel Elie Mamane explained that XMMS supported the formats he needed and did not get in his way. His message of 12 July contained perhaps the most succinct description of what many people wanted from their audio software: “I'm just a guy that wants sound-play to just work.”[^mamane]

In August, Josselin Mouette argued that those who wanted XMMS to remain in Debian should take responsibility for maintaining it and its obsolete toolkit. Julien Blache was reluctant to remove the package before there was a satisfactory replacement, citing stability and usability issues in the alternatives. Ben Finney disagreed with that requirement. William Pitcock, meanwhile, pointed to the newer Audacious 1.3 release as having addressed many of the complaints.[^blache][^finney][^pitcock]

Reading the entire exchange, it is apparent that the disagreement extended beyond the user interface. Replacing an application could also mean replacing its plugins, and the suitability of an alternative depended on which of those plugins a person used. For Debian maintainers, keeping XMMS also meant retaining a library they were trying to retire.

A formal removal request was filed in January 2008, just two months after the final upstream release.[^debianbug]

### After Debian and Ubuntu

In November 2008, Ubuntu developer Dustin Kirkland asked why XMMS was no longer in the Universe repository. He recognized that upstream development had effectively ended, but XMMS continued to work reliably for the HTTP audio streams he listened to. He had therefore been building it in his own package archive for each Ubuntu release. Kees Cook responded with the Debian and Ubuntu removal records and suggested other players.[^ubuntu]

Kirkland was not the only user to keep building XMMS. A personal package repository hosted at the Norwegian University of Science and Technology describes the continuing demand for the player after its removal from Debian and Ubuntu.[^packages] That page also pointed readers to instructions for building XMMS from source or installing an older package.[^packages]

## 2026: XMMS Classic

XMMS Classic continues development of the original XMMS 1.2.11 source code. It is an independent open-source project, separate from the original team, XMMS2 and Audacious. The intention is to make the original player usable on current Linux systems without abandoning the aspects of its design that made it distinctive.[^classic][^architecture]

The GTK+ 1.x code is being replaced with GTK4, while the classic skin format, separate player windows and plugin architecture are retained. One of the more unusual problems in this work concerns window management: the old main player, equalizer and playlist editor were designed to dock against one another. In a Wayland session, XMMS Classic currently runs these skinned panels through XWayland to retain their docking behavior. Other windows can run natively on Wayland.[^architecture]

The original sources remain the basis for this work, rather than serving only as a specification for a new music player. Some parts of the old implementation can be kept; others need to change as libraries, desktop environments and audio systems evolve.

There is still room for the more eccentric side of XMMS development. Among the new visualization plugins is a Santa DJ, which can be seen on the [project homepage](./).[^homepage] It would probably have been quite at home among the third-party visualizations of the early 2000s.

## XMMS at a glance

| Year | Milestone |
| --- | --- |
| 1997 | X11Amp begins, developed by Peter and Mikael Alm. |
| 1998 | Early X11Amp versions circulate; Debian discusses packaging and licensing. |
| 1999 | X11Amp has skin support and becomes XMMS, with sponsorship from 4Front Technologies. |
| 2000 | XMMS 1.0.0 is released. |
| 2000–2004 | XMMS becomes a familiar Linux audio application, with an active plugin ecosystem. |
| 2002 | The separate XMMS2 project begins. |
| 2003 | Beep Media Player emerges as a GTK+ 2 port; XMMS2 adopts a client-server architecture. |
| 2005 | The BMP lineage continues in Audacious. |
| 2006 | Gentoo announces its intention to remove XMMS from Portage. |
| 2007 | XMMS 1.2.11, the final original release, arrives one day after the project's tenth anniversary. |
| 2008 | Debian removes XMMS; Ubuntu users also face its disappearance from the official repositories. |
| 2026 | XMMS Classic brings the original codebase forward to modern GTK4-based Linux systems. |

## Explore the history yourself

For a description of XMMS and its plugins as they were in use in 2004, see Dave Phillips's [article in Linux Journal](https://www.linuxjournal.com/article/7273). The [Audacious history page](https://audacious-media-player.org/history) provides downloads of the final original XMMS and BMP releases. The archived release notes, distribution manuals, mailing lists and IRC logs linked below are also worth exploring.

The current [XMMS Classic architecture page](architecture.html) documents the modernization of the original codebase. The [source code](https://github.com/xmms-classic/xmms-classic) is available on GitHub, and the [homepage](./) contains information about installing and trying the player.

## Sources and notes

The earliest years are reconstructed from surviving contemporary documentation and later project histories. Release notes and mailing-list records take precedence where available. Dates in the timeline refer to the original projects, not to later packaging or mirroring dates. Individual mailing-list posts and IRC remarks represent the views of their authors, not necessarily those of an entire project.

Two early sources remain incomplete: the [13 June 1999 SlashNET developer discussion](https://web.archive.org/web/20070828/http://www.slashnet.org/forums/xmms-19990613.html), cited in later accounts, and the LinuxPower interview announced by LWN in August 1999. Their full texts could not be retrieved for this article. The original `xmms-devel` messages indexed by the XMMS2 wiki were not recovered directly either; the index is cited only as evidence of the topics it lists.

[^prehistory]: XMMS2 project wiki, [History / Prehistory](https://web.archive.org/web/20100828120028/http://xmms2.org/wiki/History/Prehistory), archived 28 August 2010. Also available as a [mirror of the project wiki](https://github-wiki-see.page/m/nesciens/xmms2-wiki/wiki/History-Prehistory). A retrospective chronology of Winamp, X11Amp and XMMS.
[^debian1998]: Ben Gertzfield, [Intention to package x11amp](https://lists.debian.org/debian-devel/1998/05/msg00407.html), Debian development mailing list, 7 May 1998.
[^debian1998nov]: Debian development mailing list, [discussion of x11ampg licensing and distribution](https://lists.debian.org/debian-devel/1998/11/msg00573.html), 7 November 1998.
[^howto]: Yoo C. Chung, [Linux Sound Playing HOWTO](https://www.ibiblio.org/pub/linux/docs/howto/other-formats/html_single/Sound-Playing-HOWTO.html), version 1.6, 11 August 1998, section on X11Amp.
[^sponsor]: 4Front Technologies, [historical press archive](https://open-sound-system.github.io/4Front-Tech-Website/press.html), entry for 10 June 1999.
[^slashdot]: Slashdot, [X11Amp Changes Name To XMMS And Gets Sponsored](https://news.slashdot.org/story/99/06/11/1540224/x11amp-changes-name-to-xmms-and-gets-sponsored), 11 June 1999.
[^readme]: XMMS development team, `README` in the [XMMS 1.2.11 source archive](https://fossies.org/linux/misc/old/xmms-1.2.11.tar.gz/), archived source documentation. See also the [Debian source archive's XMMS README](https://sources.debian.org/src/xmms/1%3A1.2.10%2B20061101-1etch1/README) and the [source archive linked by Audacious](https://audacious-media-player.org/history).
[^redhat61]: Red Hat Linux 6.1, [reference guide package descriptions](https://legacy.redhat.com/pub/redhat/linux/6.1/en/os/i386/doc/rhref/x8228.htm), including XMMS 0.9.1.
[^redhat70]: Red Hat Linux 7.0, [original i386 RPM archive](https://legacy.redhat.com/pub/redhat/linux/7.0/en/os/i386/RedHat/RPMS/), including XMMS 1.2.2.
[^redhat73]: Red Hat Linux 7.3, [Official Getting Started Guide: Playing MP3s](https://legacy.redhat.com/pub/redhat/linux/7.3/de/doc/RH-DOCS/rhl-gsg-en-7.3/s1-play-mp3s.html).
[^ljplugins]: Dave Phillips, [Getting the Most from XMMS with Plugins](https://www.linuxjournal.com/article/7273), *Linux Journal*, 1 March 2004. Contemporary description of the awards, interface, formats and third-party extensions.
[^freebsd]: FreeBSD, 5.3-RELEASE amd64 [audio](https://archive.freebsd.org/ports/amd64/packages-5.3-release/audio/) and [graphics](https://archive.freebsd.org/ports/amd64/packages-5.3-release/graphics/?C=N&O=D) package archives, 2004.
[^fsm]: *Free Software Magazine*, [From XMMS to Audacious](https://freesoftwaremagazine.com/articles/from_xmms_to_audacious/), discussion of GTK incompatibility and the fork lineage.
[^bmp]: Beep Media Player, [historical SourceForge releases](https://sourceforge.net/projects/beepmp/files/OldFiles/), including November 2003 builds.
[^audacious]: Audacious development team, [History](https://audacious-media-player.org/history), with historical source downloads and an account of the XMMS–BMP–Audacious lineage.
[^xmms2about]: XMMS2 project, [About XMMS2](https://web.archive.org/web/20100417140444/https://xmms2.org/wiki/About), archived 17 April 2010.
[^xmms2code]: XMMS2 project, [source repositories](https://github.com/xmms2).
[^news]: XMMS development team, `NEWS` in the [XMMS 1.2.11 source archive](https://fossies.org/linux/misc/old/xmms-1.2.11.tar.gz/), 16 November 2007. The release notes are also reproduced in a [contemporary Linux.org.ru announcement](https://www.linux.org.ru/news/opensource/2275584).
[^changelog]: XMMS development team, `ChangeLog` in the [XMMS 1.2.11 source archive](https://fossies.org/linux/misc/old/xmms-1.2.11.tar.gz/), 16 November 2007.
[^debianremove]: Debian development discussion, [Considerations for 'xmms' removal from Debian](https://lwn.net/Articles/240518/), reproduced by LWN in July 2007.
[^debianbug]: Debian bug tracker, [Bug #461309: removal of xmms](https://bugs.debian.org/461309), January 2008.
[^ubuntu]: Ubuntu development mailing list, [package removal explanation?](https://lists.ubuntu.com/archives/ubuntu-devel/2008-November/026876.html), November 2008.
[^packages]: [XMMS packages for Debian and Ubuntu](https://www.pvv.ntnu.no/~knuta/xmms/), a historical third-party package page documenting continued user demand.
[^classic]: XMMS Classic, [source repository and project README](https://github.com/xmms-classic/xmms-classic).
[^architecture]: XMMS Classic, [Player architecture](https://xmms-classic.github.io/architecture.html), project documentation.
[^homepage]: XMMS Classic, [project homepage](https://xmms-classic.github.io/), including the Santa DJ visualization demonstration.

[^renameletter]: Debian development mailing list, [Re: what happened to x11amp](https://lists.debian.org/debian-devel/1999/10/msg00093.html), October 1999. The reply quotes Kenneth Scharf's 1 October message.
[^linuxpower]: *Linux Weekly News*, [Development section, 26 August 1999](https://lwn.net/1999/0826/devel.php3), XMMS item. The surviving notice identifies the interviewees; the interview itself was not recovered.
[^slashdot100]: Slashdot, [XMMS 1.0.0 Released](https://news.slashdot.org/story/00/01/28/089230/xmms-100-released), 28 January 2000, including contemporary reader comments.
[^infopipe]: WWWWolf, [xmms](https://everything2.com/title/XMMS), Everything2, 7 March 2002. A contemporary, self-reported user setup, not a project announcement.
[^xmmsfaq]: XMMS team, `FAQ` in the [XMMS 1.2.11 source archive](https://fossies.org/linux/misc/old/xmms-1.2.11.tar.gz/), General section, question g1.
[^xmms1index]: XMMS2 wiki, [Xmms1](https://github-wiki-see.page/m/xmms2/wiki/wiki/Xmms1), preserved index of XMMS1 issues and original `xmms-devel` messages. The index was accessible via search extracts, but the linked original message bodies could not be retrieved.
[^gstperformance]: GStreamer development mailing list, [Daily IRC logs](https://sourceforge.net/p/gstreamer/mailman/message/5843716/), 2001, conversation around 13:12–13:21. Public archived chat, accessed through indexed excerpts; not a formal performance test.
[^gstplugins]: GStreamer development mailing list, [Daily IRC logs](https://sourceforge.net/p/gstreamer/mailman/gstreamer-devel/thread/E14oHes-0004wY-00%40smash/), 2001, discussion around 04:38–04:40; see also [related archived log](https://sourceforge.net/p/gstreamer/mailman/gstreamer-devel/thread/E14jvw3-0005dm-00%40smash/). The suggestion is not evidence of a delivered integration.
[^xmms2ancient]: XMMS2 team, [History: Ancient](https://github-wiki-see.page/m/nesciens/xmms2-wiki/wiki/History-Ancient), preserved retrospective project chronology.
[^xmms2readme]: XMMS2 team, [README in the Debian source archive](https://sources.debian.org/src/xmms2/0.2DrGonzo-4.1/README), contemporary description of the project's origins and goals.
[^xmms2jokes]: XMMS2 wiki, [IRC Quotes 2006](https://github-wiki-see.page/m/xmms2/wiki/wiki/IRC-Quotes-2006), entry for 21 November 2006. A curated humorous excerpt from the successor's IRC community, not a transcript of the original XMMS team.
[^xmms2meetings]: XMMS2 wiki, [IRC Meeting](https://github-wiki-see.page/m/xmms2/wiki/wiki/IRC-Meeting), describing the regular meetings begun on 20 November 2006; [wiki index](https://github-wiki-see.page/m/xmms2/wiki/wiki_index) lists surviving agendas and minutes.
[^gentoo]: Diego Elio Pettenò, [My personal birthday present…](https://flameeyes.blog/2006/10/23/my-personal-birthday-present/), 23 October 2006. Contemporary Gentoo developer blog post announcing planned removal.
[^popcon]: Adam Cécile, [Re: Considerations for 'xmms' removal from Debian](https://lists.debian.org/debian-devel/2007/07/msg00027.html), 2 July 2007, including José Miguel Parrella Romero's quoted proposal and its popcon figures. Numbers describe the reporting population at that time, not worldwide usage.
[^kapil]: Kapil Hari Paranjape, [Re: Considerations for 'xmms' removal from Debian](https://lists.debian.org/debian-devel/2007/07/msg00208.html), 8 July 2007.
[^mamane]: Lionel Elie Mamane, [Re: Considerations for 'xmms' removal from Debian](https://lists.debian.org/debian-devel/2007/07/msg00317.html), 12 July 2007.
[^blache]: Julien Blache, [Re: Considerations for 'xmms' removal from Debian](https://lists.debian.org/debian-devel/2007/08/msg00516.html), 10 August 2007, quoting Josselin Mouette's maintenance argument.
[^finney]: Ben Finney, [Re: Considerations for 'xmms' removal from Debian](https://lists.debian.org/debian-devel/2007/08/msg00532.html), 11 August 2007.
[^pitcock]: William Pitcock, [Re: Considerations for 'xmms' removal from Debian](https://lists.debian.org/debian-devel/2007/08/msg00564.html), 12 August 2007.

[^earlyskins]: Debian changes mailing list, [New Debian powerpc Packages](https://lists.debian.org/debian-changes/1999/05/msg00039.html), May 1999, X11Amp 0.9b1.1-2 package changelog.
