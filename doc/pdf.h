// MIT License - see LICENSE
//
// Overview page about Nt PDF for the NDoc documentation. This file holds only a
// documentation comment and is not part of the library.

/*!
    \page nt-pdf.html
    \title Using Nt PDF
    \brief How to open PDF documents, render their pages, read and search their text, and show them in a widget.

    Nt PDF reads PDF documents with the API of Qt PDF. It has two libraries: \c Nt::Pdf, with QPdfDocument and
    its models, needs only Nt GUI; \c Nt::PdfWidgets adds QPdfView and QPdfPageSelector for applications that use
    Nt Widgets.

    \code
    find_package(Nt6 REQUIRED)
    add_executable(reader main.cpp)
    target_link_libraries(reader PRIVATE Nt::PdfWidgets)   # or Nt::Pdf, without widgets
    \endcode

    A project written for Qt finds it as \c{find_package(Qt6 COMPONENTS Pdf PdfWidgets)} and links with
    \c Qt6::Pdf and \c Qt6::PdfWidgets.

    \section1 Opening a Document

    QPdfDocument::load() opens a file and returns at once with the result. A document that is encrypted opens
    with its user password or its owner password, which is set first:

    \code
    QPdfDocument document;
    document.setPassword(password);
    switch (document.load(path)) {
    case QPdfDocument::Error::None:
        break;
    case QPdfDocument::Error::IncorrectPassword:
        return askForPassword();
    default:
        return showError(tr("%1 is not a PDF document").arg(path));
    }
    qDebug() << document.pageCount() << document.metaData(QPdfDocument::MetaDataField::Title);
    \endcode

    A document can also be read from any QIODevice: a buffer, a resource, or a network reply that is still
    receiving data. status() is QPdfDocument::Status::Loading until the reply has delivered all of it.

    \section1 Rendering Pages

    Page sizes are in points, 1/72 inch, as the page is shown: QPdfDocument::pagePointSize() of a page whose
    /Rotate is 90 is its width and height swapped. render() draws a page into an image of any size, stretched over
    it. As in Qt, the image is transparent where the page draws nothing; give it a fill colour to show it as paper:

    \code
    const QSizeF points = document.pagePointSize(page);
    const qreal dpi = 150;
    const QImage image = document.render(page, (points * dpi / 72).toSize(), {}, QImage::Format_ARGB32, Qt::white);
    \endcode

    QPdfDocumentRenderOptions rotates the page, draws annotations, renders in grey, or renders one part of a page
    at a large size, as a viewer does when it zooms in:

    \code
    QPdfDocumentRenderOptions options;
    options.setScaledSize(QSize(4000, 5200));        // the whole page at this size...
    options.setScaledClipRect(QRect(1200, 800, 800, 600)); // ...of which this part
    const QImage tile = document.render(page, QSize(800, 600), options);
    \endcode

    render() can be called from any thread, and QPdfPageRenderer does so for you: it renders requested pages in the
    threads of the global QThreadPool and delivers them with QPdfPageRenderer::pageRendered().

    \section1 Text

    QPdfDocument::getAllText() returns the text of a page; getSelection() returns the text between two points, and
    getSelectionAtIndex() a range of characters. A QPdfSelection holds the text and its rectangles, one per line,
    in points from the top left corner of the page:

    \code
    const QPdfSelection selection = document.getSelection(page, pressPoint, releasePoint);
    selection.copyToClipboard();
    for (const QPolygonF &line : selection.bounds())
        highlight(page, line.boundingRect());
    \endcode

    The text is decoded from the ToUnicode maps of the fonts, or else from their glyph names and their own
    character tables. Ligatures are given as their letters, and the spaces and line breaks that the layout implies
    are added: QPdfSelection::text() reads as the page does.

    QPdfSearchModel searches every page and has one row per result, a QPdfLink to the place where it was found
    with some of the text around it:

    \code
    QPdfSearchModel search;
    search.setDocument(&document);
    search.setSearchString("warranty");
    for (int i = 0; i < search.count(); ++i) {
        const QPdfLink result = search.resultAtIndex(i);
        qDebug() << document.pageLabel(result.page()) << result.contextBefore() + result.contextAfter();
    }
    \endcode

    \section1 Outline, Links and Labels

    QPdfBookmarkModel is the outline of the document as a tree; QPdfLinkModel is the links of one page, and
    QPdfLinkModel::linkAt() finds the one under a point. Page labels, like "iv" or "A-3", come from
    QPdfDocument::pageLabel() and lead back to a page with pageIndexForLabel().

    \section1 Showing a Document

    QPdfView shows the pages in a scroll area, one at a time or all of them, at a zoom factor or fitted to its width
    or to the view. Its QPdfPageNavigator is where it is in the document, with a history for back and forward
    buttons:

    \code
    auto *view = new QPdfView(this);
    view->setDocument(document);
    view->setPageMode(QPdfView::PageMode::MultiPage);
    view->setZoomMode(QPdfView::ZoomMode::FitToWidth);
    connect(backAction, &QAction::triggered, view->pageNavigator(), &QPdfPageNavigator::back);
    connect(bookmarksView, &QTreeView::activated, this, [view](const QModelIndex &index) {
        view->pageNavigator()->jump(index.data(int(QPdfBookmarkModel::Role::Page)).toInt(),
                                    index.data(int(QPdfBookmarkModel::Role::Location)).toPointF());
    });
    \endcode

    With a search model, QPdfView highlights the results on its pages, and
    QPdfView::setCurrentSearchResultIndex() scrolls to one.

    \section1 What Is Supported

    Nt PDF is written from ISO 32000-2. It reads PDF 1.0 to 2.0: cross-reference tables and streams, object
    streams and incremental updates, and files whose cross-reference data is wrong or missing, which are rebuilt
    from their objects. Streams may be compressed with Flate or LZW (with PNG and TIFF predictors), or encoded in
    hexadecimal, base-85 or run lengths; JPEG images are decoded by Nt GUI. Encrypted files are read with the
    standard security handler: RC4 with keys of 40 to 128 bits, AES-128 and AES-256.

    Pages are drawn with the antialiased rasterizer of Nt GUI: paths with every stroke attribute, clipping, the
    device, CIE-based, ICC, indexed, separation and DeviceN colour spaces, functions of all four types, axial,
    radial and function-based shadings, tiling and shading patterns, images with soft masks, stencil masks and
    colour keys, form XObjects, transparency groups, soft masks, the blend modes and opacity. Embedded Type 1,
    CFF, TrueType and OpenType fonts are read with FreeType; fonts that are not embedded are replaced by the
    system fonts that fontconfig finds for their names; Type 3 fonts are drawn from their glyph procedures.
    CMYK colours are converted as PDFium converts them, so that documents look as they do in Qt.

    Not supported: JPEG 2000, CCITT fax and JBIG2 images, mesh shadings (types 4 to 7), predefined CJK CMaps other
    than the identity ones, optional content (all layers are shown), XFA forms, and the QML types of Qt PDF.

    Documents are untrusted input. The parser and renderer limit nesting and the size of what they allocate, and
    have been run under AddressSanitizer and UndefinedBehaviorSanitizer on hundreds of real documents and on
    hundreds of damaged ones.

    \sa {Nt PDF C++ Classes}, {Nt PDF Widgets C++ Classes}
*/
