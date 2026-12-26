#include <QApplication>
#include <QFile>
#include <QHeaderView>
#include <QPersistentModelIndex>
#include <QTableView>
#include <QTemporaryDir>
#include <QtTest>

#include <TabsPlsCore/CurrentDirectoryFileOp.hpp>

#include "FileBrowserViewModelSwitcher.hpp"
#include "FileListViewModel.hpp"

class FileListViewModelTest : public QObject {
    Q_OBJECT

  private slots:
    void sortsColumnsAndKeepsRowsTogether();
    void headerClicksToggleSorting();
    void sortingIsDisabledInFlatView();
};

static void CreateFile(const QString& path, int size, qint64 modified) {
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    QCOMPARE(file.write(QByteArray(size, 'x')), qint64(size));
    QVERIFY(file.flush());
    QVERIFY(file.setFileTime(QDateTime::fromSecsSinceEpoch(modified), QFileDevice::FileModificationTime));
}

static QStringList Names(const FileListViewModel& model) {
    QStringList names;
    for (int row = 0; row < model.rowCount(); ++row)
        names.append(model.data(model.index(row, 0), Qt::DisplayRole).toString());
    return names;
}

void FileListViewModelTest::sortsColumnsAndKeepsRowsTogether() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QVERIFY(QDir(dir.path()).mkdir("folder"));
    CreateFile(dir.filePath("alpha"), 2000, 1700000200);
    CreateFile(dir.filePath("beta"), 20, 1700000300);
    CreateFile(dir.filePath("gamma"), 100, 1700000100);

    FileListViewModel model(nullptr, *QApplication::style(), dir.path());
    QTRY_VERIFY_WITH_TIMEOUT(!model.IsLoading(), 5000);
    int alphaRow = Names(model).indexOf("alpha");
    QVERIFY(alphaRow > 0);
    const auto alphaPath = model.data(model.index(alphaRow, 0), Qt::UserRole).toString();
    QPersistentModelIndex alpha(model.index(alphaRow, 0));

    model.sort(0, Qt::AscendingOrder);
    QCOMPARE(Names(model), QStringList({"..", "folder", "alpha", "beta", "gamma"}));
    model.sort(0, Qt::DescendingOrder);
    QCOMPARE(Names(model), QStringList({"..", "folder", "gamma", "beta", "alpha"}));
    model.sort(1, Qt::AscendingOrder);
    QCOMPARE(Names(model), QStringList({"..", "folder", "beta", "gamma", "alpha"}));
    model.sort(1, Qt::DescendingOrder);
    QCOMPARE(Names(model), QStringList({"..", "folder", "alpha", "gamma", "beta"}));
    model.sort(2, Qt::AscendingOrder);
    QCOMPARE(Names(model), QStringList({"..", "folder", "gamma", "alpha", "beta"}));
    model.sort(2, Qt::DescendingOrder);
    QCOMPARE(Names(model), QStringList({"..", "folder", "beta", "alpha", "gamma"}));

    QCOMPARE(alpha.data(Qt::DisplayRole).toString(), QString("alpha"));
    QCOMPARE(alpha.data(Qt::UserRole).toString(), alphaPath);
    QVERIFY(alpha.flags() & Qt::ItemIsEditable);
    QVERIFY(!(model.flags(model.index(0, 0)) & Qt::ItemIsEditable));
    QVERIFY(!(model.flags(model.index(alpha.row(), 1)) & Qt::ItemIsEditable));

    QPixmap pixmap(2, 2);
    pixmap.fill(Qt::red);
    const QIcon icon(pixmap);
    QVERIFY(QMetaObject::invokeMethod(&model, "RefreshIcon", Qt::DirectConnection, Q_ARG(QIcon, icon),
                                      Q_ARG(QString, alphaPath), Q_ARG(QVariant, QVariant(alphaRow))));
    QCOMPARE(qvariant_cast<QIcon>(alpha.data(Qt::DecorationRole)).cacheKey(), icon.cacheKey());

    model.RefreshDirectory(dir.path());
    QTRY_VERIFY_WITH_TIMEOUT(!model.IsLoading(), 5000);
    QCOMPARE(Names(model), QStringList({"..", "folder", "beta", "alpha", "gamma"}));

    const auto beta = model.index(Names(model).indexOf("beta"), 0);
    QVERIFY(model.setData(beta, "delta", Qt::EditRole));
    QTRY_VERIFY_WITH_TIMEOUT(!model.IsLoading(), 5000);
    QCOMPARE(Names(model), QStringList({"..", "folder", "delta", "alpha", "gamma"}));
    QCOMPARE(model.data(model.index(2, 0), Qt::UserRole).toString(), dir.filePath("delta"));
}

void FileListViewModelTest::headerClicksToggleSorting() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    CreateFile(dir.filePath("a"), 2000, 1700000100);
    CreateFile(dir.filePath("b"), 20, 1700000200);
    FileListViewModel model(nullptr, *QApplication::style(), dir.path());
    QTRY_VERIFY_WITH_TIMEOUT(!model.IsLoading(), 5000);
    QTableView table;
    table.setModel(&model);
    table.horizontalHeader()->setSortIndicator(0, Qt::AscendingOrder);
    table.setSortingEnabled(true);
    table.show();
    QVERIFY(QTest::qWaitForWindowExposed(&table));

    auto* header = table.horizontalHeader();
    const QPoint sizeHeader(header->sectionViewportPosition(1) + header->sectionSize(1) / 2, header->height() / 2);
    QTest::mouseClick(header->viewport(), Qt::LeftButton, Qt::NoModifier, sizeHeader);
    QCOMPARE(Names(model), QStringList({"..", "b", "a"}));
    QTest::mouseClick(header->viewport(), Qt::LeftButton, Qt::NoModifier, sizeHeader);
    QCOMPARE(Names(model), QStringList({"..", "a", "b"}));
}

void FileListViewModelTest::sortingIsDisabledInFlatView() {
    class DirectoryProvider : public CurrentDirectoryFileOp {
      public:
        explicit DirectoryProvider(FileSystem::Directory directory) : m_directory(std::move(directory)) {}
        FileSystem::Directory GetCurrentDir() const override { return m_directory; }

      private:
        FileSystem::Directory m_directory;
    };

    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const auto directory = FileSystem::Directory::FromPath(dir.path().toStdWString());
    QVERIFY(directory.has_value());
    auto provider = std::make_shared<DirectoryProvider>(*directory);
    QWidget owner;
    QTableView table;
    table.setModel(new FileListViewModel(&owner, *owner.style(), dir.path()));
    FileBrowserViewModelSwitcher switcher(table, provider);
    QVERIFY(table.isSortingEnabled());

    switcher.RequestFlatModel();
    QVERIFY(!table.isSortingEnabled());
    QVERIFY(!table.horizontalHeader()->isSortIndicatorShown());

    switcher.RequestHierarchyModel();
    QVERIFY(table.isSortingEnabled());
    QVERIFY(table.horizontalHeader()->isSortIndicatorShown());
}

QTEST_MAIN(FileListViewModelTest)
#include "testFileListViewModel.moc"
