# Real music used to test the analysis

The fixtures the proofs run on are generated: kick, hat, bass and pad, first beat at
zero. They cannot tell us whether the analyser survives music. These two tracks do,
and both are CC BY 3.0, so nothing here is non-commercial or share-alike and the
repo carries no licence question if the app is sold or a demo comes out of it.

The files are not committed. A workflow step fetches them by the URLs below and runs
the analysis and a transition through the same binary the app uses.

| Track | Tempo | Length | Licence | Page | File |
|---|---|---|---|---|---|
| Keep Me, by Peyruis | 124 BPM | 2:38 | CC BY 3.0 | https://www.free-stock-music.com/peyruis-keep-me.html | https://www.free-stock-music.com/music/peyruis/mp3/peyruis-keep-me.mp3 |
| The Rooftop Club, by Le Gang | 126 BPM | 3:27 | CC BY 3.0 | https://www.free-stock-music.com/le-gang-the-rooftop-club.html | https://www.free-stock-music.com/music/le-gang/mp3/le-gang-the-rooftop-club.mp3 |

Licence text: https://creativecommons.org/licenses/by/3.0/deed.en_US

Both links were read off the page that states the licence, not built from the site's
naming pattern. If either URL stops serving the file, the step fails loudly rather
than falling back to something else.

The site serves the audio only to a request that came from the track's own page:
asked directly it answers 200 with an HTML page, which decodes as nothing and looks
exactly like a broken analyser. The step sends the page as the referer, and checks the
file against the hash below, so a changed file fails the step instead of quietly
changing the numbers.

| File | Bytes | SHA-256 |
|---|---|---|
| keep-me.mp3 | 2532831 | 51436b50c8c8ac3b6632b3af2f997c94eb3e85be1e73505440f0fac27ce0a893 |
| rooftop-club.mp3 | 4150773 | e3129f2f4b2396fc6751018fa4f274d1419c10b0ad5c89a6ec193a048e227107 |

Attribution, if these are ever used outside this repository: "Keep Me" by Peyruis and
"The Rooftop Club" by Le Gang, both from free-stock-music.com under CC BY 3.0.
