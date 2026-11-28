#include "ui/dialogs/CropImageDialog.h"

#include "app/I18n.h"
#include "ui/widgets/CropImageView.h"

#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

CropImageDialog::CropImageDialog(const QImage& image, QWidget* parent) : QDialog(parent), m_source(image)
{
    setWindowTitle(tr("Crop image"));
    setWindowIcon(QIcon(QStringLiteral(":/icons/app.png")));
    setModal(true);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(18, 16, 18, 14);
    layout->setSpacing(12);

    m_view = new CropImageView(this);
    m_view->setObjectName(QStringLiteral("CropImageView"));
    m_view->SetImage(m_source);
    m_view->SetChangeHandler([this]() { UpdateSizeLabel(); });
    layout->addWidget(m_view, 1);

    auto* footer = new QHBoxLayout();
    footer->setSpacing(10);
    m_sizeLabel = new QLabel(this);
    m_sizeLabel->setObjectName(QStringLiteral("CropImageSizeLabel"));
    footer->addWidget(m_sizeLabel);
    auto* hint = new QLabel(tr("Drag the handles to keep only the area you want"), this);
    hint->setObjectName(QStringLiteral("DialogHint"));
    footer->addWidget(hint, 1);
    layout->addLayout(footer);

    auto* buttons = new QDialogButtonBox(this);
    auto* resetButton = buttons->addButton(tr("Reset"), QDialogButtonBox::ResetRole);
    resetButton->setObjectName(QStringLiteral("CropImageResetButton"));
    auto* cropButton = buttons->addButton(tr("Crop"), QDialogButtonBox::AcceptRole);
    cropButton->setObjectName(QStringLiteral("CropImageAcceptButton"));
    buttons->addButton(tr("Cancel"), QDialogButtonBox::RejectRole);
    connect(resetButton, &QPushButton::clicked, this, &CropImageDialog::ResetCrop);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);

    UpdateSizeLabel();
    resize(760, 600);
}

QImage CropImageDialog::CroppedImage() const
{
    const QRect rect = m_view ? m_view->CropRect() : QRect();
    if (m_source.isNull() || rect.isEmpty()) {
        return m_source;
    }
    if (rect == QRect(QPoint(0, 0), m_source.size())) {
        return m_source;
    }
    return m_source.copy(rect);
}

void CropImageDialog::SetCropRect(const QRect& rect)
{
    if (m_view) {
        m_view->SetCropRect(rect);
    }
    UpdateSizeLabel();
    update();
}

QRect CropImageDialog::CropRect() const
{
    return m_view ? m_view->CropRect() : QRect();
}

void CropImageDialog::ResetCrop()
{
    SetCropRect(QRect(QPoint(0, 0), m_source.size()));
}

void CropImageDialog::UpdateSizeLabel()
{
    if (!m_sizeLabel) {
        return;
    }
    const QRect rect = CropRect();
    m_sizeLabel->setText(tr("%1 × %2 px").arg(qMax(0, rect.width())).arg(qMax(0, rect.height())));
}
