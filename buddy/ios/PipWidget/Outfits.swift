// Made by make_page.py from pip-festive.json. Don't edit by hand.
import AppIntents

enum OutfitChoice: String, AppEnum {
    case nude = ""
    case o_newyear = "newyear"
    case o_lunarnewyear = "lunarnewyear"
    case o_valentines = "valentines"
    case o_eidfitr = "eidfitr"
    case o_eidadha = "eidadha"
    case o_mar10 = "mar10"
    case o_holi = "holi"
    case o_piday = "piday"
    case o_stpatricks = "stpatricks"
    case o_nowruz = "nowruz"
    case o_passover = "passover"
    case o_easter = "easter"
    case o_vaisakhi = "vaisakhi"
    case o_starwars = "starwars"
    case o_gokuday = "gokuday"
    case o_vesak = "vesak"
    case o_canadaday = "canadaday"
    case o_roshhashanah = "roshhashanah"
    case o_diwali = "diwali"
    case o_halloween = "halloween"
    case o_gurpurab = "gurpurab"
    case o_hanukkah = "hanukkah"
    case o_christmas = "christmas"

    static var typeDisplayRepresentation: TypeDisplayRepresentation = "Outfit"
    static var caseDisplayRepresentations: [OutfitChoice: DisplayRepresentation] = [
        .nude: "Nude",
        .o_newyear: "New Year",
        .o_lunarnewyear: "Lunar New Year",
        .o_valentines: "Valentine's Day",
        .o_eidfitr: "Eid al-Fitr",
        .o_eidadha: "Eid al-Adha",
        .o_mar10: "MAR10 Day",
        .o_holi: "Holi",
        .o_piday: "Pi Day",
        .o_stpatricks: "St. Patrick's Day",
        .o_nowruz: "Nowruz",
        .o_passover: "Passover",
        .o_easter: "Easter",
        .o_vaisakhi: "Vaisakhi",
        .o_starwars: "Star Wars Day",
        .o_gokuday: "Goku Day",
        .o_vesak: "Vesak",
        .o_canadaday: "Canada Day",
        .o_roshhashanah: "Rosh Hashanah",
        .o_diwali: "Diwali",
        .o_halloween: "Halloween",
        .o_gurpurab: "Guru Nanak Gurpurab",
        .o_hanukkah: "Hanukkah",
        .o_christmas: "Christmas",
    ]
}

enum SkinChoice: String, AppEnum {
    case minty = ""
    case c_marshmallow = "marshmallow"
    case c_cherry = "cherry"
    case c_tangerine = "tangerine"
    case c_lemon = "lemon"
    case c_blueberry = "blueberry"
    case c_indigo = "indigo"
    case c_lavender = "lavender"
    case c_prism = "prism"

    static var typeDisplayRepresentation: TypeDisplayRepresentation = "Colour"
    static var caseDisplayRepresentations: [SkinChoice: DisplayRepresentation] = [
        .minty: "Pip",
        .c_marshmallow: "Sumo",
        .c_cherry: "Rick",
        .c_tangerine: "Hip",
        .c_lemon: "Zip",
        .c_blueberry: "Sip",
        .c_indigo: "Kip",
        .c_lavender: "Steve",
        .c_prism: "Dave",
    ]
}
