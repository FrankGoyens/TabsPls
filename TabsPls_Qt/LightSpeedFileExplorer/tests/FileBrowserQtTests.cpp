#include <QApplication>
#include <QDir>
#include <QFile>
#include <QLineEdit>
#include <QProgressBar>
#include <QSemaphore>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QThreadPool>
#include <QtConcurrent/QtConcurrentRun>

#include "CurrentDirectoryFileOpQtImpl.hpp"
#include "FileListTableView.hpp"
#include "FileListTableViewWithFilter.hpp"
#include "FileListViewModel.hpp"
#include "FileSystemDefsConversion.hpp"

class PoolBlocker {
  public:
    PoolBlocker() : pool(*QThreadPool::globalInstance()), previousLimit(pool.maxThreadCount()) {
        pool.setMaxThreadCount(1);
        future = QtConcurrent::run([this] {
            started.release();
            release.acquire();
        });
        started.acquire();
    }

    ~PoolBlocker() {
        Unblock();
        future.waitForFinished();
        pool.setMaxThreadCount(previousLimit);
    }

    void Unblock() {
        if (!unblocked) {
            unblocked = true;
            release.release();
        }
    }

  private:
    QThreadPool& pool;
    int previousLimit;
    QSemaphore started;
    QSemaphore release;
    QFuture<void> future;
    bool unblocked = false;
};

class FileBrowserQtTests : public QObject {
    Q_OBJECT

  private slots:
    void latestDirectoryWinsAndIndicatorIsDelayed();
    void completedStaleResultIsIgnored();
    void failedLoadReportsError();
    void sortingWhileLoadingUsesNewDirectory();
    void switchingModelsHidesIndicator();
    void destroyingModelDuringLoadIsSafe();
};

void FileBrowserQtTests::latestDirectoryWinsAndIndicatorIsDelayed() {
    QTemporaryDir first;
    QTemporaryDir second;
    QVERIFY(first.isValid());
    QVERIFY(second.isValid());
    QFile file(second.filePath("new.txt"));
    QVERIFY(file.open(QIODevice::WriteOnly));
    QCOMPARE(file.write("hello"), qint64(5));
    file.close();
    QVERIFY(QDir(second.path()).mkdir("folder"));

    const auto directory = FileSystem::Directory::FromPath(FileSystem::StringConversion::ToRawPath(first.path()));
    QVERIFY(directory.has_value());
    auto fileOp = std::make_shared<CurrentDirectoryFileOpQtImpl>(*directory);
    PoolBlocker blocker;
    QWidget owner;
    auto model = std::make_unique<FileListViewModel>(&owner, *QApplication::style(), first.path());
    auto* modelPtr = model.get();
    FileListTableViewWithFilter widget(fileOp, std::move(model));
    widget.show();
    auto* bar = widget.findChild<QProgressBar*>();
    QVERIFY(bar);
    QVERIFY(!bar->isVisible());
    QTest::qWait(850);
    QVERIFY(!bar->isVisible());
    QTRY_VERIFY_WITH_TIMEOUT(bar->isVisible(), 700);
    QCOMPARE(bar->minimum(), 0);
    QCOMPARE(bar->maximum(), 0);

    modelPtr->ChangeDirectory(second.path());
    QVERIFY(!bar->isVisible());
    auto* filter = widget.findChild<QLineEdit*>();
    QVERIFY(filter);
    filter->setText("new");
    blocker.Unblock();
    QTRY_VERIFY_WITH_TIMEOUT(!modelPtr->IsLoading(), 5000);
    QVERIFY(!bar->isVisible());
    QCOMPARE(modelPtr->rowCount(), 3);
    QCOMPARE(modelPtr->data(modelPtr->index(0, 0), Qt::DisplayRole).toString(), QString(".."));
    QCOMPARE(modelPtr->data(modelPtr->index(1, 0), Qt::DisplayRole).toString(), QString("folder"));
    QCOMPARE(modelPtr->data(modelPtr->index(2, 0), Qt::DisplayRole).toString(), QString("new.txt"));
    QCOMPARE(modelPtr->data(modelPtr->index(2, 0), Qt::UserRole).toString(), second.filePath("new.txt"));
    QCOMPARE(modelPtr->data(modelPtr->index(2, 1), Qt::DisplayRole).toString(), QString("5 B"));
    QVERIFY(widget.GetFileListTableView().isRowHidden(1));
    QVERIFY(!widget.GetFileListTableView().isRowHidden(2));
    QTest::qWait(1100);
    QVERIFY(!bar->isVisible());
}

void FileBrowserQtTests::completedStaleResultIsIgnored() {
    QTemporaryDir first;
    QTemporaryDir second;
    QVERIFY(first.isValid());
    QVERIFY(second.isValid());
    QFile oldFile(first.filePath("old.txt"));
    QVERIFY(oldFile.open(QIODevice::WriteOnly));
    oldFile.close();
    QFile newFile(second.filePath("new.txt"));
    QVERIFY(newFile.open(QIODevice::WriteOnly));
    newFile.close();

    FileListViewModel model(nullptr, *QApplication::style(), first.path());
    QVERIFY(QThreadPool::globalInstance()->waitForDone(5000));
    model.ChangeDirectory(second.path());
    QTRY_VERIFY_WITH_TIMEOUT(!model.IsLoading(), 5000);
    QCOMPARE(model.rowCount(), 2);
    QCOMPARE(model.data(model.index(1, 0), Qt::DisplayRole).toString(), QString("new.txt"));
}

void FileBrowserQtTests::failedLoadReportsError() {
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    FileListViewModel model(nullptr, *QApplication::style(), directory.path());
    QTRY_VERIFY_WITH_TIMEOUT(!model.IsLoading(), 5000);
    QSignalSpy errors(&model, &FileListViewModel::directoryLoadFailed);
    model.ChangeDirectory(directory.filePath("missing"));
    QTRY_COMPARE_WITH_TIMEOUT(errors.size(), 1, 5000);
    QVERIFY(!errors.front().front().toString().isEmpty());
    QCOMPARE(model.rowCount(), 0);
    QVERIFY(!model.IsLoading());
}

void FileBrowserQtTests::sortingWhileLoadingUsesNewDirectory() {
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    QFile a(directory.filePath("a"));
    QFile b(directory.filePath("b"));
    QVERIFY(a.open(QIODevice::WriteOnly));
    QVERIFY(b.open(QIODevice::WriteOnly));
    a.close();
    b.close();

    FileListViewModel model(nullptr, *QApplication::style(), directory.path());
    QTRY_VERIFY_WITH_TIMEOUT(!model.IsLoading(), 5000);
    model.sort(0, Qt::AscendingOrder);
    PoolBlocker blocker;
    model.RefreshDirectory(directory.path());
    QCOMPARE(model.rowCount(), 0);
    model.sort(0, Qt::DescendingOrder);
    blocker.Unblock();
    QTRY_VERIFY_WITH_TIMEOUT(!model.IsLoading(), 5000);
    QCOMPARE(model.rowCount(), 3);
    QCOMPARE(model.data(model.index(1, 0), Qt::DisplayRole).toString(), QString("b"));
    QCOMPARE(model.data(model.index(2, 0), Qt::DisplayRole).toString(), QString("a"));
}

void FileBrowserQtTests::switchingModelsHidesIndicator() {
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const auto dir = FileSystem::Directory::FromPath(FileSystem::StringConversion::ToRawPath(directory.path()));
    QVERIFY(dir.has_value());
    auto fileOp = std::make_shared<CurrentDirectoryFileOpQtImpl>(*dir);
    PoolBlocker blocker;
    auto model = std::make_unique<FileListViewModel>(nullptr, *QApplication::style(), directory.path());
    // The switcher uses the model's widget parent when creating its replacement.
    QWidget owner;
    model->setParent(&owner);
    FileListTableViewWithFilter widget(fileOp, std::move(model));
    widget.show();
    auto* bar = widget.findChild<QProgressBar*>();
    QVERIFY(bar);
    QTRY_VERIFY_WITH_TIMEOUT(bar->isVisible(), 2000);
    widget.RequestFlatModel();
    QVERIFY(!bar->isVisible());
    blocker.Unblock();
}

void FileBrowserQtTests::destroyingModelDuringLoadIsSafe() {
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    PoolBlocker blocker;
    {
        FileListViewModel model(nullptr, *QApplication::style(), directory.path());
        QVERIFY(model.IsLoading());
    }
    blocker.Unblock();
    QTRY_COMPARE_WITH_TIMEOUT(QThreadPool::globalInstance()->activeThreadCount(), 0, 5000);
}

QTEST_MAIN(FileBrowserQtTests)
#include "FileBrowserQtTests.moc"
