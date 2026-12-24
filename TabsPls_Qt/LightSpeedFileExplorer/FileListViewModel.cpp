#include "FileListViewModel.hpp"

#include <algorithm>
#include <numeric>

#include <QCollator>
#include <QFutureWatcher>
#include <QStyle>
#include <QThreadPool>
#include <QtConcurrent/QtConcurrentRun>

#include <TabsPlsCore/FileSystem.hpp>
#include <TabsPlsCore/FileSystemAlgorithm.hpp>
#include <TabsPlsCore/FileSystemDirectory.hpp>
#include <TabsPlsCore/FileSystemOp.hpp>
#include <TabsPlsCore/TargetDirectoryConstraints.hpp>

#include "AssociatedIconProvider.hpp"
#include "FileEntryModel.hpp"
#include "FileSystemDefsConversion.hpp"
#include "IconRetrievalRunnable.hpp"

using FileSystem::StringConversion::FromRawPath;
using FileSystem::StringConversion::ToRawPath;

namespace {
const std::vector<QString> tableHeaders = {QObject::tr("Name"), QObject::tr("Size"), QObject::tr("Date modified")};

struct DirectoryContents {
    std::vector<QString> names;
    std::vector<QString> sizes;
    std::vector<QString> dates;
    std::vector<QString> paths;
    std::vector<FileEntryModel::FileEntry> fileEntries;
    int fileCount = 0;
    int parentRowCount = 0;
    QString error;
};

DirectoryContents RetrieveDirectoryContents(const QString& directory, const std::atomic_bool& cancelled) {
    DirectoryContents result;
    try {
        const auto rawPath = ToRawPath(directory);
        const auto dir = FileSystem::Directory::FromPath(rawPath);
        if (!dir || TargetDirectoryConstraints::IsIncompleteWindowsRootPath(rawPath)) {
            result.error = QObject::tr("The directory is not accessible.");
            return result;
        }

        std::vector<FileSystem::FilePath> files;
        std::vector<FileSystem::Directory> dirs;

        for (const auto& entry : FileSystem::GetFilesInDirectory(*dir)) {
            if (cancelled)
                return {};
            if (auto file = FileSystem::FilePath::FromPath(entry)) {
                files.emplace_back(*file);
                continue;
            }

            if (auto subdir = FileSystem::Directory::FromPath(entry))
                dirs.emplace_back(*subdir);
        }

        if (!TargetDirectoryConstraints::DirIsRoot(rawPath)) {
            result.names.emplace_back("..");
            result.sizes.emplace_back("");
            result.dates.emplace_back("");
            result.paths.emplace_back("..");
            result.parentRowCount = 1;
        }

        result.fileCount = static_cast<int>(files.size());
        for (const auto& file : files) {
            if (cancelled)
                return {};
            const auto size = FileSystem::GetFileSize(file);
            const auto modified = FileSystem::GetLastWriteTime(file);
            result.fileEntries.push_back({file, modified, size});
            result.names.push_back(FromRawPath(FileSystem::GetFilename(file)));
            result.sizes.push_back(FileEntryModel::FormatSize(size));
            result.dates.push_back(FileEntryModel::FormatDateLastModified(modified));
            result.paths.push_back(FromRawPath(file.path()));
        }
        for (const auto& subdir : dirs) {
            if (cancelled)
                return {};
            result.names.push_back(FromRawPath(FileSystem::GetDirectoryname(subdir)));
            result.sizes.emplace_back("");
            result.dates.emplace_back("");
            result.paths.push_back(FromRawPath(subdir.path()));
        }
    } catch (const std::exception& e) {
        result.error = QString::fromLocal8Bit(e.what());
    }
    return result;
}
} // namespace

FileListViewModel::FileListViewModel(QObject* parent, QStyle& styleProvider, const QString& initialDirectory)
    : QAbstractTableModel(parent), m_styleProvider(styleProvider) {
    ChangeDirectory(initialDirectory);
}

FileListViewModel::~FileListViewModel() noexcept {
    if (m_cancelled)
        *m_cancelled = true;
}

QVariant FileListViewModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() < 0 || static_cast<size_t>(index.row()) >= m_displayName.size() ||
        index.row() >= static_cast<int>(m_rowOrder.size()))
        return {};

    const auto row = m_rowOrder[index.row()];
    switch (role) {
    case Qt::EditRole:
    case Qt::DisplayRole:
        if (const auto& displayColumn = GetDisplayDataForColumn(index.column())) {
            return displayColumn->get()[row];
        }
        return "";
    case Qt::UserRole:
        return m_fullPaths[row];
    case Qt::DecorationRole:
        if (index.column() == 0) {
            if (row >= m_parentRowCount && row < m_parentRowCount + m_fileCount)
                StartIconRetrieval(row);
            return m_icons[row];
        }
        break;
    default:
        break;
    }

    return {};
}

std::optional<std::reference_wrapper<const std::vector<QString>>>
FileListViewModel::GetDisplayDataForColumn(int column) const {
    switch (column) {
    case 0:
        return m_displayName;
    case 1:
        return m_displaySize;
    case 2:
        return m_displayDateModified;
    }
    return {};
}

bool FileListViewModel::ShouldProceedWithRename(int row, int col, const QString& value) {
    if (const auto displayDataRef = GetDisplayDataForColumn(col)) {
        if (row < displayDataRef->get().size()) {
            if (displayDataRef->get()[row] != value) {
                return true;
            }
            // Current value is the same as new value, don't proceed with rename as this will give an error
        } else {
            assert(!"Row index is out of range");
        }
    } else {
        assert(!"There should be a corresponding display column");
    }
    return false;
}

bool FileListViewModel::setData(const QModelIndex& index, const QVariant& value, int role) {
    if (!index.isValid() || index.row() < 0 || index.row() >= static_cast<int>(m_rowOrder.size()))
        return false;

    const auto row = m_rowOrder[index.row()];
    if (value.type() == QVariant::Type::String) {

        if (!ShouldProceedWithRename(row, index.column(), value.toString())) {
            return false;
        }

        const auto fullPathAtIndex = ToRawPath(data(index, Qt::UserRole).toString());

        std::optional<std::pair<FileSystem::RawPath, FileSystem::RawPath>> renameCall = {};
        FileSystem::RawPath parentPath;

        if (const auto dir = FileSystem::Directory::FromPath(fullPathAtIndex)) {
            parentPath = FileSystem::Algorithm::StripTrailingPathSeparators(dir->Parent().path());
            if (FileSystem::Algorithm::StripTrailingPathSeparators(dir->path()) == parentPath)
                return false;

            renameCall = std::make_pair(
                dir->path(), parentPath + FileSystem::Separator() +
                                 FileSystem::Algorithm::StripLeadingPathSeparators(ToRawPath(value.toString())));
        } else if (const auto file = FileSystem::FilePath::FromPath(fullPathAtIndex)) {
            parentPath = FileSystem::Algorithm::StripTrailingPathSeparators(
                FileSystem::Directory::FromFilePathParent(*file).path());
            renameCall = std::make_pair(
                file->path(), parentPath + FileSystem::Separator() +
                                  FileSystem::Algorithm::StripLeadingPathSeparators(ToRawPath(value.toString())));
        }

        if (!renameCall)
            return false;

        try {
            FileSystem::Op::Rename(renameCall->first, renameCall->second);
            RefreshDirectory(FromRawPath(parentPath));
        } catch (const FileSystem::Op::RenameException& e) {
            m_error = e.message;
            return false;
        }

        return true;
    } else if (role == Qt::DecorationRole && value.type() == QVariant::Type::Icon) {
        m_icons[row] = qvariant_cast<QIcon>(value);
        return true;
    }
    return false;
}

Qt::ItemFlags FileListViewModel::flags(const QModelIndex& index) const {
    const auto defaultFlags = QAbstractTableModel::flags(index);

    if (m_displayName.empty())
        return defaultFlags;

    // The parent directory field should be readonly
    if (index.isValid() && data(index, Qt::UserRole).toString() == "..")
        return defaultFlags;

    // Anything other than the name field should be readonly
    if (index.column() > 0)
        return defaultFlags;

    return QAbstractTableModel::flags(index) | Qt::ItemFlag::ItemIsEditable;
}

void FileListViewModel::ChangeDirectory(const QString& dir) {
    if (m_cancelled)
        *m_cancelled = true;
    m_cancelled = std::make_shared<std::atomic_bool>(false);
    const auto cancelled = m_cancelled;

    beginResetModel();
    m_displayName.clear();
    m_displaySize.clear();
    m_displayDateModified.clear();
    m_fullPaths.clear();
    m_icons.clear();
    m_fileEntries.clear();
    m_rowOrder.clear();
    m_requestedIconRows.clear();
    m_fileCount = 0;
    m_parentRowCount = 0;
    endResetModel();

    m_loading = true;
    emit loadingChanged(true);
    auto* watcher = new QFutureWatcher<DirectoryContents>(this);
    connect(watcher, &QFutureWatcher<DirectoryContents>::finished, this, [this, watcher, cancelled] {
        watcher->deleteLater();
        if (*cancelled)
            return;
        auto result = watcher->future().takeResult();

        if (!result.error.isEmpty()) {
            m_loading = false;
            emit loadingChanged(false);
            if (!*cancelled)
                emit directoryLoadFailed(result.error);
            return;
        }

        if (!result.names.empty()) {
            beginInsertRows({}, 0, static_cast<int>(result.names.size()) - 1);
            m_displayName = std::move(result.names);
            m_displaySize = std::move(result.sizes);
            m_displayDateModified = std::move(result.dates);
            m_fullPaths = std::move(result.paths);
            m_fileEntries = std::move(result.fileEntries);
            m_fileCount = result.fileCount;
            m_parentRowCount = result.parentRowCount;
            const auto dirIcon = m_styleProvider.standardIcon(QStyle::SP_DirIcon);
            const auto fileIcon = m_styleProvider.standardIcon(QStyle::SP_FileIcon);
            m_icons.assign(m_displayName.size(), dirIcon);
            std::fill_n(m_icons.begin() + m_parentRowCount, m_fileCount, fileIcon);
            m_rowOrder.resize(m_displayName.size());
            std::iota(m_rowOrder.begin(), m_rowOrder.end(), 0);
            SortRows();
            endInsertRows();
        }
        if (*cancelled)
            return;
        m_loading = false;
        emit loadingChanged(false);
    });
    watcher->setFuture(QtConcurrent::run([dir, cancelled] {
        if (*cancelled)
            return DirectoryContents{};
        return RetrieveDirectoryContents(dir, *cancelled);
    }));
}

void FileListViewModel::RefreshDirectory(const QString& dir) { ChangeDirectory(dir); }

std::optional<std::string> FileListViewModel::ClaimError() {
    auto temp = m_error;
    m_error = {};
    return temp;
}

void FileListViewModel::StartIconRetrieval(int row) const {
    if (!AssociatedIconProvider::ComponentIsAvailable() || m_requestedIconRows.contains(row))
        return;
    m_requestedIconRows.insert(row);
    auto* runnable = new IconRetrievalRunnable(ToRawPath(m_fullPaths[row]), row);
    connect(runnable, &IconRetrievalRunnable::resultReady, this, &FileListViewModel::RefreshIcon);
    QThreadPool::globalInstance()->start(runnable);
}

int FileListViewModel::rowCount(const QModelIndex&) const { return static_cast<int>(m_displayName.size()); }

void FileListViewModel::SortRows() {
    if (m_sortColumn < 0)
        return;

    const int firstEntry = !m_fullPaths.empty() && m_fullPaths.front() == ".." ? 1 : 0;
    const int firstDirectory = firstEntry + static_cast<int>(m_fileEntries.size());
    QCollator collator;
    collator.setCaseSensitivity(Qt::CaseInsensitive);
    collator.setNumericMode(true);

    std::sort(m_rowOrder.begin() + firstEntry, m_rowOrder.end(), [&](int left, int right) {
        const bool leftIsDirectory = left >= firstDirectory;
        const bool rightIsDirectory = right >= firstDirectory;
        if (leftIsDirectory != rightIsDirectory)
            return leftIsDirectory;

        int comparison = 0;
        if (!leftIsDirectory && m_sortColumn == 1) {
            const auto leftSize = m_fileEntries[left - firstEntry].size;
            const auto rightSize = m_fileEntries[right - firstEntry].size;
            comparison = (leftSize > rightSize) - (leftSize < rightSize);
        } else if (!leftIsDirectory && m_sortColumn == 2) {
            const auto leftDate = m_fileEntries[left - firstEntry].lastModificationDate;
            const auto rightDate = m_fileEntries[right - firstEntry].lastModificationDate;
            comparison = (leftDate > rightDate) - (leftDate < rightDate);
        }
        if (comparison == 0)
            comparison = collator.compare(m_displayName[left], m_displayName[right]);
        if (comparison == 0)
            comparison = QString::compare(m_displayName[left], m_displayName[right], Qt::CaseSensitive);
        if (comparison == 0)
            return left < right;
        return m_sortOrder == Qt::AscendingOrder ? comparison < 0 : comparison > 0;
    });
}

void FileListViewModel::sort(int column, Qt::SortOrder order) {
    if (column < 0 || column >= columnCount())
        return;

    m_sortColumn = column;
    m_sortOrder = order;
    emit layoutAboutToBeChanged({}, QAbstractItemModel::VerticalSortHint);
    const auto oldIndexes = persistentIndexList();
    const auto oldOrder = m_rowOrder;
    SortRows();

    std::vector<int> newRows(m_rowOrder.size());
    for (int row = 0; row < static_cast<int>(m_rowOrder.size()); ++row)
        newRows[m_rowOrder[row]] = row;
    QModelIndexList newIndexes;
    newIndexes.reserve(oldIndexes.size());
    for (const auto& index : oldIndexes)
        newIndexes.append(this->index(newRows[oldOrder[index.row()]], index.column()));
    changePersistentIndexList(oldIndexes, newIndexes);
    emit layoutChanged({}, QAbstractItemModel::VerticalSortHint);
}

QVariant FileListViewModel::headerData(int section, Qt::Orientation, int role) const {
    if (static_cast<unsigned>(section) >= tableHeaders.size())
        return {};

    switch (role) {
    case Qt::DisplayRole:
        return tableHeaders[section];
    default:
        break;
    }

    return {};
}

void FileListViewModel::RefreshIcon(QIcon icon, const QString& fullPath, QVariant reference) {
    if (m_fullPaths.empty() || reference.type() != QVariant::Int)
        return;

    int index = reference.toInt();

    /*Don't update unless it's still the right filepath for the given index
    Also don't update when the index is out of range*/
    if (index >= 0 && index < m_icons.size() && index < m_fullPaths.size() && m_fullPaths[index] == fullPath) {
        const auto row = std::find(m_rowOrder.begin(), m_rowOrder.end(), index);
        if (row == m_rowOrder.end())
            return;
        const auto modelIndex = createIndex(static_cast<int>(std::distance(m_rowOrder.begin(), row)), 0);
        if (setData(modelIndex, icon, Qt::DecorationRole)) {
            emit dataChanged(modelIndex, modelIndex, {Qt::DecorationRole});
        }
    }
}
