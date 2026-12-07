OpenCE : Faber — Modular Armor & Community .ocetags Packs
========================================================

Drop custom modular armor .ocetags packs into this directory or into:
  Faber_data/custom_tags/

How OpenCE Cross-Compatibility Works:
1. All networked player units remain standard stock `cyborg_mp` at simulation
   and physics level, preserving 100% network protocol v44 parity, hitboxes,
   first-person weapon hands, and vehicle animations with vanilla OpenCE peers.
2. FaberCE applies modular region permutations (`region_perms[8]`), 2-Color
   Primary + Secondary + Visor armor tinting, and Sangheili Elite visual
   substitution (`characters\elite\elite`, `characters\elite\elite special`)
   cleanly at render time in `source/render/render_objects.c`.
3. To create a custom modular Spartan or Elite armor pack:
   - Author a `mod2` model tag using the standard 19-bone `cyborg` skeleton
     (or 26-bone `elite` skeleton) with up to 8 named regions / permutations.
   - Package it as a `.ocetags` donor cache and place it in `Faber_data/custom_tags/`
     or `Faber_data/cosmetics/armor_packs/`.
   - Stock Xbox Sangheili Elite tags are automatically extracted once on first
     load from installed campaign maps (`b40.map`, `a30.map`, `a50.map`, `a10.map`)
     into `Faber_data/custom_tags/`.
