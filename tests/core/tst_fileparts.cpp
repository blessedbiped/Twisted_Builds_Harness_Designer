// SPDX-License-Identifier: GPL-3.0-or-later
// The parts of a harness file beside the user's library: the file's are used, compared,
// numbered, taken over; and what a copy saved for sharing carries.
#include "bom/Bom.h"
#include "bom/Cost.h"
#include "bom/SharedCopy.h"
#include "calc/Bundle.h"
#include "calc/Idents.h"
#include "io/HarnessJson.h"
#include "model/FileParts.h"

#include <QTest>

using namespace tbh;
using namespace Qt::StringLiterals;

namespace {

ConnectorPart housing(const QString &number, const QString &description)
{
    ConnectorPart p;
    p.partNumber = number;
    p.description = description;
    p.cavityLabels = {u"1"_s};
    return p;
}

PinPart terminal(const QString &number, const QString &crimper)
{
    PinPart p;
    p.partNumber = number;
    p.tools.crimper = crimper;
    return p;
}

Sleeving shrink(const QString &id, double inside, double shrunk)
{
    Sleeving s;
    s.id = id;
    s.family = u"Shrink"_s;
    s.kind = SleevingKind::HeatShrink;
    s.sizeLabel = id;
    s.innerDiameterMm = inside;
    s.recoveredDiameterMm = shrunk;
    return s;
}

IdentPart ident(const QString &number, int digit, bool approximate)
{
    IdentPart p;
    p.partNumber = number;
    p.digit = digit;
    p.approximate = approximate;
    return p;
}

// C1 (H1, terminal T1) to C2 (H2) by one 18 AWG wire of type "w", 500 mm.
Harness harness()
{
    Harness h;
    Connector a;
    a.id = u"c1"_s;
    a.label = u"C1"_s;
    a.partNumber = u"H1"_s;
    Pin pin;
    pin.id = u"p1"_s;
    pin.label = u"1"_s;
    pin.terminalPartNumber = u"T1"_s;
    a.pins = {pin};
    Connector b = a;
    b.id = u"c2"_s;
    b.label = u"C2"_s;
    b.partNumber = u"H2"_s;
    b.pins[0].id = u"p2"_s;
    b.pins[0].terminalPartNumber.clear();
    h.connectors = {a, b};
    Wire w;
    w.id = u"w1"_s;
    w.endA = PinRef{u"c1"_s, u"p1"_s};
    w.endB = PinRef{u"c2"_s, u"p2"_s};
    w.gauge = {18, GaugeSystem::Awg};
    w.wireTypeId = u"w"_s;
    w.lengthOverrideMm = 500;
    h.wires = {w};
    return h;
}

Library fileLibrary()
{
    Library l;
    l.wireTypes = {WireType{u"w"_s, u"GXL"_s, {{{18, GaugeSystem::Awg}, 2.0}}, false, {}}};
    l.connectorParts = {housing(u"H1"_s, u"file"_s), housing(u"H2"_s, u"file"_s)};
    l.pinParts = {terminal(u"T1"_s, u"AF8"_s)};
    return l;
}

} // namespace

class TestFileParts : public QObject
{
    Q_OBJECT

private slots:
    void theFileWins()
    {
        Library user;
        user.connectorParts = {housing(u"OTHER"_s, u"mine"_s), housing(u"H1"_s, u"mine"_s), housing(u"LAST"_s, u"mine"_s)};
        user.connectorParts[1].viewImage = "photo";
        user.pinParts = {terminal(u"T1"_s, u"mine"_s)};
        user.setPrice({PriceKind::Part, u"H1"_s, 1.5, 1, {}});
        user.setPrice({PriceKind::Part, u"T1"_s, 0.25, 1, {}});
        Library file = fileLibrary();
        file.pinParts[0].tools = {}; // left out by the sender
        file.setPrice({PriceKind::Part, u"H1"_s, 9, 1, {}});
        const Library l = harnessLibrary(user, file);
        QCOMPARE(l.connectorPart(u"H1"_s)->description, u"file"_s);
        // What the file does not have is the user's: the picture, the tools, other parts, prices.
        QCOMPARE(l.connectorPart(u"H1"_s)->viewImage, QByteArray("photo"));
        QCOMPARE(l.pinPart(PinPartKind::Terminal, u"T1"_s)->tools.crimper, u"mine"_s);
        QCOMPARE(l.price(PriceKind::Part, u"T1"_s)->price, 0.25);
        QCOMPARE(l.price(PriceKind::Part, u"H1"_s)->price, 9.0);
        // The user's order, then what they lack.
        QStringList order;
        for (const ConnectorPart &p : l.connectorParts)
            order << p.partNumber;
        QCOMPARE(order, (QStringList{u"OTHER"_s, u"H1"_s, u"LAST"_s, u"H2"_s}));
        QCOMPARE(harnessLibrary(user, {}), user);
    }

    // Auto picks the file's heat shrink and ident markers before better ones the reader has.
    void automaticChoicesStay()
    {
        Harness h = harness();
        Splice s;
        s.id = u"s"_s;
        s.covering.kind = SpliceCoveringKind::HeatShrink;
        h.splices = {s};
        h.wires[0].endB = SpliceRef{u"s"_s};
        // One 2 mm wire. Both sizes go over it and shrink onto it; 3 mm is the smallest that does.
        const Library user = [] {
            Library l = fileLibrary();
            l.sleevings = {shrink(u"3"_s, 3, 1), shrink(u"4"_s, 4, 1), shrink(u"9"_s, 9, 4)};
            l.identParts = {ident(u"CHECKED"_s, 1, false), ident(u"FILE"_s, 1, true)};
            return l;
        }();
        QCOMPARE(calc::spliceCoveringPart(h, user, s).sleeving->id, u"3"_s);
        QCOMPARE(calc::identPartFor(user, 1, 2.0)->partNumber, u"CHECKED"_s);
        Library file;
        file.sleevings = {shrink(u"4"_s, 4, 1)};
        file.identParts = {ident(u"FILE"_s, 1, true)};
        const Library l = harnessLibrary(user, file);
        QCOMPARE(calc::spliceCoveringPart(h, l, s).sleeving->id, u"4"_s);
        QCOMPARE(calc::identPartFor(l, 1, 2.0)->partNumber, u"FILE"_s);
        // The file's no longer fits (9 mm shrinks to 4 mm, loose on 2 mm): the reader's does.
        file.sleevings = {shrink(u"9"_s, 9, 4)};
        QCOMPARE(calc::spliceCoveringPart(h, harnessLibrary(user, file), s).sleeving->id, u"3"_s);
        // Saving does not write where they came from, and embeds the pick.
        QCOMPARE(usedLibraryEntries(h, l).sleevings.size(), size_t(1));
        QCOMPARE(usedLibraryEntries(h, l).fromFile, Library::FromFile{});
    }

    void libraryEditsReachTheHarness()
    {
        Library file = fileLibrary();
        file.identParts = {ident(u"SEED"_s, 1, true), ident(u"SEED"_s, 2, true)};
        file.setPrice({PriceKind::Part, u"H1"_s, 9, 1, {}});
        file.setPrice({PriceKind::Part, u"H2"_s, 9, 1, {}});
        Library before;
        before.connectorParts = {housing(u"H1"_s, u"mine"_s), housing(u"H2"_s, u"mine"_s)};
        before.setPrice({PriceKind::Part, u"H1"_s, 1, 1, {}});
        QCOMPARE(embeddedAfterEdits(file, before, before), file); // differing is no edit
        Library after = before;
        after.connectorParts[0].description = u"corrected"_s;
        after.identParts = {ident(u"KIT"_s, 1, false)};
        after.clearPrice(PriceKind::Part, u"H1"_s);
        const Library left = embeddedAfterEdits(file, before, after);
        QVERIFY(!left.connectorPart(u"H1"_s) && left.connectorPart(u"H2"_s) && left.pinParts.size() == 1);
        QVERIFY(!left.identPart(1, u"SEED"_s) && left.identPart(2, u"SEED"_s));
        QVERIFY(!left.price(PriceKind::Part, u"H1"_s) && left.price(PriceKind::Part, u"H2"_s));
    }

    void differences()
    {
        auto text = [](const LibraryEntry &file, const LibraryEntry &mine, Units units = Units::Millimeters) {
            QStringList lines;
            for (const EntryDifference &d : entryDifferences(file, mine, units))
                lines << d.field + u'|' + d.file + u'|' + d.mine;
            return lines;
        };
        WireType file = fileLibrary().wireTypes[0];
        WireType mine = file;
        mine.approximate = true;
        QVERIFY(text(file, mine).isEmpty()); // only marked otherwise
        mine.outerDiameters = {{{18, GaugeSystem::Awg}, 2.54}, {{20, GaugeSystem::Awg}, 1.8}};
        // 2.0 / 25.4 = 0.0787, 2.54 / 25.4 = 0.1, 1.8 / 25.4 = 0.0709
        QCOMPARE(text(file, mine, Units::Inches), (QStringList{u"Diameter, 18 AWG|0.079 in|0.100 in"_s, u"Diameter, 20 AWG||0.071 in"_s}));
        // A picture only the user has is no difference; one only the file has is.
        ConnectorPart a = housing(u"H"_s, u"x"_s), b = a;
        b.viewImage = "photo";
        QVERIFY(text(a, b).isEmpty());
        QCOMPARE(text(b, a), QStringList{u"Picture|1 KB|"_s});
        ConnectorPart c = b;
        c.viewImage = "other";
        QCOMPARE(text(b, c), QStringList{u"Picture|1 KB|1 KB"_s});
    }

    void numberedCopies()
    {
        auto name = [](const LibraryEntry &e, const Library &l) {
            const NumberedCopy copy = numberedCopy(e, l);
            return entryName(copy.entry) + (copy.alreadyThere ? u"!"_s : QString());
        };
        Library l;
        l.connectorParts = {housing(u"H1"_s, u"mine"_s)};
        const ConnectorPart file = housing(u"H1"_s, u"file"_s);
        QCOMPARE(name(file, l), u"H1 (1)"_s);
        l.connectorParts.push_back(housing(u"H1 (1)"_s, u"another"_s));
        QCOMPARE(name(file, l), u"H1 (2)"_s);
        l.connectorParts.push_back(housing(u"H1 (2)"_s, u"file"_s));
        QCOMPARE(name(file, l), u"H1 (2)!"_s); // saved before: not once more
        // A numbered part from someone else's library goes on counting.
        QCOMPARE(name(housing(u"H1 (1)"_s, u"new"_s), l), u"H1 (3)"_s);
        // Named by the user, with an id of its own.
        const WireType type = fileLibrary().wireTypes[0];
        const auto copy = std::get<WireType>(numberedCopy(type, fileLibrary()).entry);
        QCOMPARE(copy.name, u"GXL (1)"_s);
        QVERIFY(copy.id != type.id && !copy.id.isEmpty());
        QCOMPARE(name(shrink(u"1/4 in"_s, 6, 3), l), u"Shrink 1/4 in (1)"_s);
    }

    // Each choice, on a library that has H1 and T1 differently and no H2.
    void actions()
    {
        const Harness h = harness();
        Library user;
        user.connectorParts = {housing(u"H1"_s, u"mine"_s)};
        user.connectorParts[0].viewImage = "photo";
        user.pinParts = {terminal(u"T1"_s, u"mine"_s)};
        user.wireTypes = fileLibrary().wireTypes;
        const Library file = fileLibrary();
        const std::vector<FilePart> parts = fileParts(h, harnessLibrary(user, file), user);
        // In library order: wire type, H1, H2, T1.
        QCOMPARE(parts.size(), size_t(4));
        QVERIFY(parts[0].same && parts[1].differs() && !parts[2].mine && parts[3].differs());

        using enum FilePartAction;
        Library writable = user, embedded = file;
        applyFilePartActions(parts, {Leave, Leave, Leave, Leave}, user, &writable, &embedded);
        QVERIFY(writable == user && embedded == file);

        applyFilePartActions(parts, {Leave, KeepBoth, Add, UseMine}, user, &writable, &embedded);
        QCOMPARE(writable.connectorPart(u"H1"_s)->description, u"mine"_s);
        QCOMPARE(writable.connectorPart(u"H1 (1)"_s)->description, u"file"_s);
        QCOMPARE(writable.connectorPart(u"H2"_s)->description, u"file"_s);
        QCOMPARE(writable.pinParts, user.pinParts);
        QVERIFY(embedded.pinParts.empty() && embedded.connectorParts.size() == 2);
        const Library now = harnessLibrary(writable, embedded);
        QCOMPARE(now.pinParts[0].tools.crimper, u"mine"_s);
        // H1 is known as H1 (1) now, everything else is the same.
        for (const FilePart &p : fileParts(h, now, writable))
            QVERIFY2(p.same || p.savedAs == u"H1 (1)"_s, qPrintable(entryName(p.file)));

        writable = user;
        embedded = file;
        applyFilePartActions(parts, {Leave, Overwrite, Leave, Overwrite}, user, &writable, &embedded);
        QCOMPARE(writable.connectorParts.size(), size_t(1));
        QCOMPARE(writable.connectorParts[0].description, u"file"_s);
        QCOMPARE(writable.connectorParts[0].viewImage, QByteArray("photo")); // the file had none
        QCOMPARE(writable.pinParts[0].tools.crimper, u"AF8"_s);
        QCOMPARE(embedded, file);
    }

    void sharedCopies()
    {
        Harness h = harness();
        h.info.author = u"Someone"_s;
        h.info.revision = u"B"_s;
        h.info.revisions = {{u"B"_s, u"Longer"_s, {}, {}}};
        h.connectors[0].notes = h.connectors[0].pins[0].notes = u"note"_s;
        h.connectors[0].picture = "photo";
        Note note;
        note.id = u"n"_s;
        Note outline = note;
        outline.id = u"o"_s;
        outline.canvas = NoteCanvas::Schematic;
        outline.frameSize = QSizeF(100, 50);
        h.notes = {note, outline};
        Library l = fileLibrary();
        l.connectorParts[0].viewImage = "picture";
        l.connectorParts.push_back(housing(u"UNUSED"_s, {}));
        l.setPrice({PriceKind::Part, u"T1"_s, 0.25, 1, {}});
        l.setPrice({PriceKind::Part, u"UNUSED"_s, 5, 1, {}});
        l.setPrice({PriceKind::Wire, wirePriceKey(u"w"_s, {18, GaugeSystem::Awg}), 0.6, 1, {}});

        const Harness plain = bom::sharedCopy(h, l, {});
        QVERIFY(plain.library.prices.empty());
        QCOMPARE(plain.library.connectorParts.size(), size_t(2));
        Harness compare = plain;
        compare.library = h.library;
        QCOMPARE(compare, h); // the harness itself is all there

        bom::SharedCopyOptions options;
        options.prices = true;
        const Harness priced = bom::sharedCopy(h, l, options);
        QCOMPARE(priced.library.prices.size(), size_t(2)); // not the unused part's
        // The same cost for someone with no library: one terminal 0.25 + 0.5 m x 0.6 = 0.30, plus waste.
        const Library theirs = harnessLibrary({}, priced.library);
        const double mine = bom::costSheet(bom::buildBom(h, l), l).total;
        QVERIFY(mine >= 0.55);
        QCOMPARE(bom::costSheet(bom::buildBom(priced, theirs), theirs).total, mine);

        const Harness bare = bom::sharedCopy(h, l, {false, false, false, false, false});
        QVERIFY(bare.info.author.isEmpty() && bare.info.revisions.empty());
        QCOMPARE(bare.info.revision, u"B"_s);
        QCOMPARE(bare.notes.size(), size_t(1));
        QCOMPARE(bare.notes[0].id, u"o"_s);
        QVERIFY(bare.connectors[0].notes.isEmpty() && bare.connectors[0].pins[0].notes.isEmpty());
        QVERIFY(bare.connectors[0].picture.isEmpty() && bare.library.connectorParts[0].viewImage.isEmpty());
        QVERIFY(bare.library.pinParts[0].tools.isEmpty());
        QString error;
        QVERIFY2(io::deserializeHarness(io::serializeHarness(bare), &error), qPrintable(error));
        QVERIFY2(io::deserializeHarness(io::serializeHarness(priced), &error), qPrintable(error));
        QCOMPARE(io::deserializeHarness(io::serializeHarness(priced), &error)->library.prices, priced.library.prices);
    }
};

QTEST_GUILESS_MAIN(TestFileParts)
#include "tst_fileparts.moc"
