#include <atomic>
#include <functional>
#include <memory>
#include <vector>

#include <QAbstractTableModel>

#include <QIcon>
#include <QSet>
#include <QString>

#include "DirectoryChanger.hpp"
#include "FileEntryModel.hpp"

class QStyle;

class FileListViewModel final : public QAbstractTableModel, public DirectoryChanger {
    Q_OBJECT

  public:
    FileListViewModel(QObject* parent, QStyle& styleProvider, const QString& initialDirectory);
    ~FileListViewModel() noexcept override;

    /*Qt table model implementation*/
    int rowCount(const QModelIndex& = QModelIndex()) const override;

    int columnCount(const QModelIndex& = QModelIndex()) const override { return 3; }

    QVariant headerData(int section, Qt::Orientation orientation, int role = Qt::DisplayRole) const override;

    QVariant data(const QModelIndex& index, int role) const override;
    bool setData(const QModelIndex& index, const QVariant& value, int role) override;
    Qt::ItemFlags flags(const QModelIndex& index) const override;
    void sort(int column, Qt::SortOrder order = Qt::AscendingOrder) override;

    QHash<int, QByteArray> roleNames() const override {
        return {{Qt::DisplayRole, "display"}, {Qt::DecorationRole, "icon_decoration"}, {Qt::UserRole, "full_paths"}};
    }

    /*TabsPls app*/

    void ChangeDirectory(const QString&) override;
    void RefreshDirectory(const QString&) override;
    std::optional<std::string> ClaimError() override;
    bool IsLoading() const { return m_loading; }

  signals:
    void loadingChanged(bool loading);
    void directoryLoadFailed(const QString& message);

  private slots:
    void RefreshIcon(QIcon, const QString& fullPath, QVariant reference);

  private:
    std::vector<QString> m_displayName;
    std::vector<QString> m_displaySize;
    std::vector<QString> m_displayDateModified;
    std::vector<QString> m_fullPaths;
    std::vector<QIcon> m_icons;
    std::vector<FileEntryModel::FileEntry> m_fileEntries;
    std::vector<int> m_rowOrder;
    int m_sortColumn = -1;
    Qt::SortOrder m_sortOrder = Qt::AscendingOrder;

    QStyle& m_styleProvider;

    std::optional<std::string> m_error;
    std::shared_ptr<std::atomic_bool> m_cancelled;
    bool m_loading = false;
    int m_fileCount = 0;
    int m_parentRowCount = 0;
    mutable QSet<int> m_requestedIconRows;

    void StartIconRetrieval(int row) const;
    void SortRows();

    std::optional<std::reference_wrapper<const std::vector<QString>>> GetDisplayDataForColumn(int column) const;
    [[nodiscard]] bool ShouldProceedWithRename(int row, int col, const QString& value);
};