/*
 * TikTron by DarthPoti - ventana de la guia (Qt)
 * Copyright (C) 2026 DarthPoti
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Una sola ventana con imagen, titulo y texto de cada paso, y botones
 * Atras / Siguiente / Cerrar. Sin Q_OBJECT (no hace falta moc).
 */
#include "guide-qt.h"

#include <QDialog>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QMainWindow>
#include <QMenu>
#include <QMenuBar>
#include <QAction>
#include <QPixmap>
#include <QPointer>
#include <QPushButton>
#include <QRegularExpression>
#include <QVBoxLayout>
#include <QWidget>
#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QDesktopServices>
#include <QFileDialog>
#include <QFormLayout>
#include <QHeaderView>
#include <QLineEdit>
#include <QProgressBar>
#include <QScrollArea>
#include <QTabWidget>
#include <QTableWidget>
#include <QTimer>
#include <QUrl>
#include <functional>
#include <map>
#include <vector>

namespace {

const int IMG_W = 560;
const int IMG_H = 260;

struct Page {
	QString chip, title, text, image;
};

QString to_html(const QString &plain)
{
	QString h = plain.toHtmlEscaped();
	/* enlaces: https://... o github.com/... */
	static const QRegularExpression url(
		QStringLiteral("((?:https?://|github\\.com/)[A-Za-z0-9._~/%#?=&+-]+[A-Za-z0-9/])"));
	QString out;
	int last = 0;
	auto it = url.globalMatch(h);
	while (it.hasNext()) {
		auto m = it.next();
		QString u = m.captured(1);
		QString href = u.startsWith(QStringLiteral("http")) ? u : QStringLiteral("https://") + u;
		out += h.mid(last, m.capturedStart(1) - last);
		out += QStringLiteral("<a href=\"%1\">%2</a>").arg(href, u);
		last = m.capturedEnd(1);
	}
	out += h.mid(last);
	out.replace(QStringLiteral("\n"), QStringLiteral("<br>"));
	return out;
}

class GuideDialog : public QDialog {
public:
	GuideDialog(QWidget *parent, const ct_guide_labels *l, std::vector<Page> pages, int start)
		: QDialog(parent),
		  pages_(std::move(pages))
	{
		setAttribute(Qt::WA_DeleteOnClose);
		setWindowTitle(QString::fromUtf8(l->window_title));
		setWindowFlag(Qt::WindowContextHelpButtonHint, false);
		doneText_ = QString::fromUtf8(l->done);
		nextText_ = QString::fromUtf8(l->next);

		auto *root = new QVBoxLayout(this);
		root->setContentsMargins(20, 20, 20, 16);
		root->setSpacing(10);

		image_ = new QLabel(this);
		image_->setFixedSize(IMG_W, IMG_H);
		image_->setAlignment(Qt::AlignCenter);
		image_->setStyleSheet(QStringLiteral("QLabel{background:#11161d;border-radius:8px;}"));
		root->addWidget(image_, 0, Qt::AlignHCenter);

		chip_ = new QLabel(this);
		chip_->setStyleSheet(QStringLiteral("QLabel{color:#e05a68;font-weight:bold;letter-spacing:1px;}"));
		root->addWidget(chip_);

		title_ = new QLabel(this);
		QFont tf = title_->font();
		tf.setPointSizeF(tf.pointSizeF() * 1.45);
		tf.setBold(true);
		title_->setFont(tf);
		title_->setWordWrap(true);
		root->addWidget(title_);

		text_ = new QLabel(this);
		text_->setWordWrap(true);
		text_->setTextFormat(Qt::RichText);
		text_->setOpenExternalLinks(true);
		text_->setTextInteractionFlags(Qt::TextBrowserInteraction);
		text_->setAlignment(Qt::AlignLeft | Qt::AlignTop);
		text_->setFixedWidth(IMG_W);
		text_->setMinimumHeight(150);
		root->addWidget(text_, 1);

		dots_ = new QLabel(this);
		dots_->setAlignment(Qt::AlignCenter);
		dots_->setTextFormat(Qt::RichText);
		root->addWidget(dots_);

		auto *row = new QHBoxLayout();
		auto *footer = new QLabel(QString::fromUtf8(l->footer), this);
		footer->setStyleSheet(QStringLiteral("QLabel{color:#7d8896;}"));
		close_ = new QPushButton(QString::fromUtf8(l->close), this);
		prev_ = new QPushButton(QStringLiteral("← ") + QString::fromUtf8(l->prev), this);
		next_ = new QPushButton(this);
		next_->setDefault(true);
		next_->setAutoDefault(true);
		prev_->setAutoDefault(false);
		close_->setAutoDefault(false);
		row->addWidget(footer);
		row->addStretch(1);
		row->addWidget(close_);
		row->addSpacing(12);
		row->addWidget(prev_);
		row->addWidget(next_);
		root->addLayout(row);

		connect(close_, &QPushButton::clicked, this, &QDialog::close);
		connect(prev_, &QPushButton::clicked, this, [this]() { go(cur_ - 1); });
		connect(next_, &QPushButton::clicked, this, [this]() {
			if (cur_ + 1 >= (int)pages_.size())
				close();
			else
				go(cur_ + 1);
		});

		go(start);
		adjustSize();
		setFixedSize(sizeHint());
	}

	void go(int i)
	{
		if (pages_.empty())
			return;
		if (i < 0)
			i = 0;
		if (i >= (int)pages_.size())
			i = (int)pages_.size() - 1;
		cur_ = i;
		const Page &p = pages_[i];

		QPixmap px;
		if (!p.image.isEmpty() && px.load(p.image)) {
			qreal dpr = devicePixelRatioF();
			px = px.scaled(QSize(IMG_W, IMG_H) * dpr, Qt::KeepAspectRatio, Qt::SmoothTransformation);
			px.setDevicePixelRatio(dpr);
			image_->setPixmap(px);
			image_->show();
		} else {
			image_->clear();
		}
		chip_->setText(p.chip.toUpper());
		chip_->setVisible(!p.chip.isEmpty());
		title_->setText(p.title);
		text_->setText(to_html(p.text));

		QString d;
		for (int k = 0; k < (int)pages_.size(); k++)
			d += k == i ? QStringLiteral("<span style=\"color:#e05a68;font-size:16px;\">●</span> ")
				    : QStringLiteral("<span style=\"color:#4a5563;font-size:16px;\">●</span> ");
		dots_->setText(d.trimmed());

		bool last = i + 1 >= (int)pages_.size();
		prev_->setEnabled(i > 0);
		next_->setText(last ? doneText_ : nextText_ + QStringLiteral(" →"));
		close_->setVisible(!last);
		next_->setFocus();
	}

protected:
	void keyPressEvent(QKeyEvent *e) override
	{
		if (e->key() == Qt::Key_Left && cur_ > 0) {
			go(cur_ - 1);
			return;
		}
		if (e->key() == Qt::Key_Right && cur_ + 1 < (int)pages_.size()) {
			go(cur_ + 1);
			return;
		}
		QDialog::keyPressEvent(e);
	}

private:
	std::vector<Page> pages_;
	int cur_ = 0;
	QString doneText_, nextText_;
	QLabel *image_, *chip_, *title_, *text_, *dots_;
	QPushButton *close_, *prev_, *next_;
};

QPointer<GuideDialog> g_dialog;

QString u8(const char *s)
{
	return s ? QString::fromUtf8(s) : QString();
}

/* En Mac, al arrancar, OBS saca su ventana principal despues de avisar de que
 * ha cargado y tapa la nuestra: se vuelve a traer delante al momento. */
void al_frente(QWidget *v)
{
	v->raise();
	v->activateWindow();
	for (int ms : {500, 2000})
		QTimer::singleShot(ms, v, [v]() {
			if (v->isVisible() && !v->isActiveWindow()) {
				v->raise();
				v->activateWindow();
			}
		});
}

} // namespace

extern "C" int ct_guide_qt_show(int abi, void *parent, const struct ct_guide_labels *labels,
				const struct ct_guide_page *pages, int count, int start)
{
	if (abi != CT_GUIDE_ABI || !labels || !pages || count <= 0)
		return 0;
	if (g_dialog) {
		g_dialog->go(start);
		g_dialog->raise();
		g_dialog->activateWindow();
		return 1;
	}
	std::vector<Page> v;
	v.reserve((size_t)count);
	for (int i = 0; i < count; i++)
		v.push_back({u8(pages[i].chip), u8(pages[i].title), u8(pages[i].text), u8(pages[i].image)});
	g_dialog = new GuideDialog(static_cast<QWidget *>(parent), labels, std::move(v), start);
	g_dialog->show();
	al_frente(g_dialog);
	return 1;
}

namespace {

QMenu *find_tools_menu(QWidget *mw)
{
	/* OBS llama "menuTools" al menu Herramientas */
	if (QMenu *m = mw->findChild<QMenu *>(QStringLiteral("menuTools")))
		return m;
	return nullptr;
}

} // namespace

extern "C" void *ct_codepoti_menu_add(int abi, void *main_window, const char *plugin_id,
				      const char *plugin_title, const char *text, int checked,
				      ct_menu_cb cb, void *data)
{
	(void)plugin_id;
	if (abi != CT_GUIDE_ABI || !main_window || !plugin_title || !text || !cb)
		return nullptr;
	QWidget *mw = static_cast<QWidget *>(main_window);
	QMenu *tools = find_tools_menu(mw);
	if (!tools)
		return nullptr;
	QMenu *root = tools->findChild<QMenu *>(QStringLiteral("CodePotiMenu"), Qt::FindDirectChildrenOnly);
	if (!root) {
		/* al principio de Herramientas, con un separador debajo */
		root = new QMenu(QStringLiteral("CodePoti"), tools);
		root->setObjectName(QStringLiteral("CodePotiMenu"));
		QAction *first = tools->actions().isEmpty() ? nullptr : tools->actions().first();
		tools->insertMenu(first, root);
		if (first)
			tools->insertSeparator(first);
	}
	QString sub_name = QStringLiteral("CodePoti.") + u8(plugin_title);
	QMenu *sub = root->findChild<QMenu *>(sub_name, Qt::FindDirectChildrenOnly);
	if (!sub) {
		sub = new QMenu(u8(plugin_title), root);
		sub->setObjectName(sub_name);
		/* en orden alfabetico, para que salgan igual los cargue quien los cargue */
		QAction *before = nullptr;
		for (QAction *a : root->actions()) {
			if (a->menu() && a->text().compare(sub->title(), Qt::CaseInsensitive) > 0) {
				before = a;
				break;
			}
		}
		root->insertMenu(before, sub);
	}
	QAction *act = sub->addAction(u8(text));
	if (checked >= 0) {
		act->setCheckable(true);
		act->setChecked(checked != 0);
	}
	QObject::connect(act, &QAction::triggered, act, [cb, data]() { cb(data); });
	return act;
}

extern "C" void ct_codepoti_menu_check(void *action, int checked)
{
	if (action)
		static_cast<QAction *>(action)->setChecked(checked != 0);
}

/* Al cerrar OBS: quita el submenu de este plugin (y CodePoti si se queda
 * vacio), para que ninguna opcion apunte a un plugin ya descargado. */
extern "C" void ct_codepoti_menu_remove(int abi, void *main_window, const char *plugin_title)
{
	if (abi != CT_GUIDE_ABI || !main_window || !plugin_title)
		return;
	QMenu *tools = find_tools_menu(static_cast<QWidget *>(main_window));
	if (!tools)
		return;
	QMenu *root = tools->findChild<QMenu *>(QStringLiteral("CodePotiMenu"), Qt::FindDirectChildrenOnly);
	if (!root)
		return;
	QMenu *sub = root->findChild<QMenu *>(QStringLiteral("CodePoti.") + u8(plugin_title),
					      Qt::FindDirectChildrenOnly);
	if (sub) {
		root->removeAction(sub->menuAction());
		delete sub;
	}
	bool empty = true;
	for (QAction *a : root->actions())
		if (!a->isSeparator())
			empty = false;
	if (empty) {
		QList<QAction *> acts = tools->actions();
		int idx = acts.indexOf(root->menuAction());
		tools->removeAction(root->menuAction());
		if (idx >= 0 && idx + 1 < acts.size() && acts[idx + 1]->isSeparator())
			tools->removeAction(acts[idx + 1]);
		delete root;
	}
}

/* ================= Panel del plugin (Ajustes + Clips) ================= */
namespace {

struct Field {
	int type;
	QString key, label, help, options;
};

/* Formulario hecho a partir de una lista de campos */
class FormDialog : public QDialog {
protected:
	explicit FormDialog(QWidget *parent) : QDialog(parent) {}
	virtual QString value(const QString &key) = 0;
	virtual void setValue(const QString &key, const QString &v) = 0;

	void addField(QFormLayout *form, const Field &f)
	{
		QWidget *w = nullptr;
		QString v = value(f.key);
		switch (f.type) {
		case CT_F_GROUP: {
			auto *l = new QLabel(QStringLiteral("<b>%1</b>").arg(f.label.toHtmlEscaped()));
			l->setStyleSheet(QStringLiteral("QLabel{color:#e05a68;margin-top:10px;}"));
			form->addRow(l);
			return;
		}
		case CT_F_INFO: {
			auto *l = new QLabel(f.label);
			l->setWordWrap(true);
			l->setTextFormat(Qt::RichText);
			l->setOpenExternalLinks(true);
			form->addRow(l);
			return;
		}
		case CT_F_CHECK: {
			auto *c = new QCheckBox(f.label);
			c->setChecked(v == QStringLiteral("1"));
			QString k = f.key;
			connect(c, &QCheckBox::toggled, this,
				[this, k](bool on) { setValue(k, on ? QStringLiteral("1") : QStringLiteral("0")); });
			w = c;
			form->addRow(QString(), wrapHelp(w, f.help));
			return;
		}
		case CT_F_COMBO: {
			auto *c = new QComboBox();
			for (const QString &opt : f.options.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
				int bar = opt.indexOf(QLatin1Char('|'));
				QString val = bar >= 0 ? opt.left(bar) : opt;
				QString txt = bar >= 0 ? opt.mid(bar + 1) : opt;
				c->addItem(txt, val);
			}
			int idx = c->findData(v);
			if (idx < 0 && !v.isEmpty()) {
				c->addItem(v, v);
				idx = c->count() - 1;
			}
			c->setCurrentIndex(idx < 0 ? 0 : idx);
			QString k = f.key;
			connect(c, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
				[this, k, c](int) { setValue(k, c->currentData().toString()); });
			w = c;
			break;
		}
		case CT_F_TEXT: {
			auto *e = new QLineEdit(v);
			QString k = f.key;
			/* al escribir y no al salir del campo: en Mac pulsar un boton no quita el foco */
			e->setMaxLength(90);
			connect(e, &QLineEdit::textChanged, this, [this, k](const QString &t) { setValue(k, t); });
			w = e;
			break;
		}
		case CT_F_FOLDER: {
			auto *box = new QWidget();
			auto *h = new QHBoxLayout(box);
			h->setContentsMargins(0, 0, 0, 0);
			auto *e = new QLineEdit(v);
			auto *b = new QPushButton(QStringLiteral("…"));
			b->setFixedWidth(36);
			h->addWidget(e, 1);
			h->addWidget(b);
			QString k = f.key;
			connect(e, &QLineEdit::editingFinished, this, [this, k, e]() { setValue(k, e->text()); });
			connect(b, &QPushButton::clicked, this, [this, k, e]() {
				QString dir = QFileDialog::getExistingDirectory(this, QString(), e->text());
				if (!dir.isEmpty()) {
					e->setText(dir);
					setValue(k, dir);
				}
			});
			w = box;
			break;
		}
		case CT_F_COLOR: {
			auto *b = new QPushButton();
			b->setFixedWidth(120);
			auto paint = [b](const QString &hex) {
				b->setText(QStringLiteral("#") + hex.toUpper());
				b->setStyleSheet(QStringLiteral("QPushButton{background:#%1;color:white;font-weight:bold;}").arg(hex));
			};
			paint(v);
			QString k = f.key;
			connect(b, &QPushButton::clicked, this, [this, k, b, paint]() {
				QColor c = QColorDialog::getColor(QColor(b->text()), this);
				if (c.isValid()) {
					QString hex = c.name().mid(1);
					paint(hex);
					setValue(k, hex);
				}
			});
			w = b;
			break;
		}
		}
		if (w)
			form->addRow(f.label, wrapHelp(w, f.help));
	}

	QWidget *wrapHelp(QWidget *w, const QString &help)
	{
		if (help.isEmpty())
			return w;
		auto *box = new QWidget();
		auto *v = new QVBoxLayout(box);
		v->setContentsMargins(0, 0, 0, 4);
		v->setSpacing(2);
		v->addWidget(w);
		auto *h = new QLabel(help);
		h->setWordWrap(true);
		h->setStyleSheet(QStringLiteral("QLabel{color:#8b95a3;font-size:11px;}"));
		v->addWidget(h);
		return box;
	}
};

/* «Editar clip»: textos, camara y subtitulos de un solo clip. No cambia nada
 * hasta pulsar el boton de convertir. */
class EditDialog : public FormDialog {
public:
	EditDialog(QWidget *parent, const QString &id, const std::vector<Field> &fields, const QStringList &txt,
		   std::function<QString(const QString &)> get, std::function<void(const QString &)> save)
		: FormDialog(parent), get_(std::move(get))
	{
		setAttribute(Qt::WA_DeleteOnClose);
		setWindowTitle(txt[0] + QStringLiteral(" · ") + get_(QStringLiteral("nombre")));
		setWindowFlag(Qt::WindowContextHelpButtonHint, false);
		auto *root = new QVBoxLayout(this);
		root->setContentsMargins(14, 14, 14, 12);
		auto *scroll = new QScrollArea(this);
		scroll->setWidgetResizable(true);
		scroll->setFrameShape(QFrame::NoFrame);
		auto *w = new QWidget(scroll);
		auto *form = new QFormLayout(w);
		form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
		form->setLabelAlignment(Qt::AlignRight | Qt::AlignVCenter);
		for (const Field &f : fields)
			addField(form, f);
		addField(form, {CT_F_GROUP, QString(), txt[3], QString(), QString()});
		const QStringList lines = get_(QStringLiteral("subs")).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
		auto *help = new QLabel(lines.isEmpty() ? txt[5] : txt[4]);
		help->setWordWrap(true);
		help->setStyleSheet(QStringLiteral("QLabel{color:#8b95a3;font-size:11px;}"));
		form->addRow(help);
		for (const QString &l : lines) {
			auto *e = new QLineEdit(l.section(QLatin1Char('\t'), 1));
			subs_.push_back(e);
			orig_.push_back(e->text());
			form->addRow(l.section(QLatin1Char('\t'), 0, 0), e);
		}
		scroll->setWidget(w);
		root->addWidget(scroll, 1);
		auto *bar = new QHBoxLayout();
		auto *no = new QPushButton(txt[2], this);
		auto *ok = new QPushButton(txt[1], this);
		no->setAutoDefault(false);
		ok->setAutoDefault(false); /* Intro en un campo no convierte sin querer */
		bar->addStretch(1);
		bar->addWidget(no);
		bar->addWidget(ok);
		root->addLayout(bar);
		connect(no, &QPushButton::clicked, this, [this]() { close(); });
		connect(ok, &QPushButton::clicked, this, [this, id, save]() {
			QString p = id + QLatin1Char('\n');
			for (const auto &c : changes_)
				p += c.first + QLatin1Char('\t') + limpio(c.second) + QLatin1Char('\n');
			for (size_t i = 0; i < subs_.size(); i++)
				if (subs_[i]->text() != orig_[i])
					p += QStringLiteral("sub\t%1\t%2\n").arg((int)i).arg(limpio(subs_[i]->text()));
			save(p);
			close();
		});
		resize(600, 640);
	}

private:
	static QString limpio(QString t)
	{
		return t.replace(QLatin1Char('\n'), QLatin1Char(' ')).replace(QLatin1Char('\t'), QLatin1Char(' '));
	}
	QString value(const QString &key) override { return key.isEmpty() ? QString() : get_(key); }
	void setValue(const QString &key, const QString &v) override { changes_[key] = v; }

	std::function<QString(const QString &)> get_;
	std::map<QString, QString> changes_;
	std::vector<QLineEdit *> subs_;
	std::vector<QString> orig_;
};

class PanelDialog : public FormDialog {
public:
	PanelDialog(QWidget *parent, const ct_panel_desc *d) : FormDialog(parent)
	{
		setAttribute(Qt::WA_DeleteOnClose);
		setWindowTitle(u8(d->window_title));
		setWindowFlag(Qt::WindowContextHelpButtonHint, false);
		get_ = d->get_value;
		set_ = d->set_value;
		rows_ = d->get_rows;
		act_ = d->action;
		data_ = d->data;
		fileTitle_ = u8(d->file_dialog_title);
		fileFilter_ = u8(d->file_filter);
		for (int i = 0; i < d->nfields; i++)
			fields_.push_back({d->fields[i].type, u8(d->fields[i].key), u8(d->fields[i].label),
					   u8(d->fields[i].help), u8(d->fields[i].options)});

		for (int i = 0; i < d->nedit; i++)
			editFields_.push_back({d->edit_fields[i].type, u8(d->edit_fields[i].key),
					       u8(d->edit_fields[i].label), u8(d->edit_fields[i].help),
					       u8(d->edit_fields[i].options)});
		editText_ = QStringList{u8(d->edit_title), u8(d->edit_save),      u8(d->edit_cancel),
					u8(d->edit_subs),  u8(d->edit_subs_help), u8(d->edit_subs_empty)};

		auto *root = new QVBoxLayout(this);
		root->setContentsMargins(14, 14, 14, 10);
		tabs_ = new QTabWidget(this);
		root->addWidget(tabs_, 1);

		/* --- Ajustes --- */
		auto *scroll = new QScrollArea(tabs_);
		scroll->setWidgetResizable(true);
		scroll->setFrameShape(QFrame::NoFrame);
		auto *form_w = new QWidget(scroll);
		auto *form = new QFormLayout(form_w);
		form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
		form->setLabelAlignment(Qt::AlignRight | Qt::AlignVCenter);
		for (const Field &f : fields_)
			addField(form, f);
		scroll->setWidget(form_w);
		tabs_->addTab(scroll, u8(d->tab_settings));

		/* --- Clips --- */
		auto *clips = new QWidget(tabs_);
		auto *cl = new QVBoxLayout(clips);
		table_ = new QTableWidget(0, 3, clips);
		table_->setHorizontalHeaderLabels({u8(d->col_state), u8(d->col_clip), u8(d->col_progress)});
		table_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
		table_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
		table_->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Fixed);
		table_->setColumnWidth(2, 120);
		table_->verticalHeader()->hide();
		table_->setSelectionBehavior(QAbstractItemView::SelectRows);
		table_->setSelectionMode(QAbstractItemView::SingleSelection);
		table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
		cl->addWidget(table_, 1);
		empty_ = new QLabel(u8(d->empty), clips);
		empty_->setWordWrap(true);
		empty_->setStyleSheet(QStringLiteral("QLabel{color:#7d8896;}"));
		cl->addWidget(empty_);
		auto *bar = new QHBoxLayout();
		auto *conv = new QPushButton(u8(d->btn_convert_file), clips);
		auto *folder = new QPushButton(u8(d->btn_open_folder), clips);
		openBtn_ = new QPushButton(u8(d->btn_open_video), clips);
		editBtn_ = new QPushButton(u8(d->btn_edit), clips);
		redoBtn_ = new QPushButton(u8(d->btn_redo), clips);
		cancelBtn_ = new QPushButton(u8(d->btn_cancel), clips);
		bar->addWidget(conv);
		bar->addWidget(folder);
		bar->addStretch(1);
		bar->addWidget(openBtn_);
		bar->addWidget(editBtn_);
		bar->addWidget(redoBtn_);
		bar->addWidget(cancelBtn_);
		cl->addLayout(bar);
		tabs_->addTab(clips, u8(d->tab_clips));

		connect(conv, &QPushButton::clicked, this, [this]() {
			QString f = QFileDialog::getOpenFileName(this, fileTitle_, QString(), fileFilter_);
			if (!f.isEmpty()) {
				call("convertir", f);
				refresh();
			}
		});
		connect(folder, &QPushButton::clicked, this, [this]() {
			QString dir = value(QStringLiteral("carpeta_efectiva"));
			if (!dir.isEmpty())
				QDesktopServices::openUrl(QUrl::fromLocalFile(dir));
		});
		connect(openBtn_, &QPushButton::clicked, this, [this]() {
			QString out = selected(4);
			if (!out.isEmpty())
				QDesktopServices::openUrl(QUrl::fromLocalFile(out));
		});
		connect(editBtn_, &QPushButton::clicked, this, [this]() { edit(); });
		connect(redoBtn_, &QPushButton::clicked, this, [this]() {
			call("rehacer", selected(0));
			refresh();
		});
		connect(cancelBtn_, &QPushButton::clicked, this, [this]() {
			call("cancelar", selected(0));
			refresh();
		});
		connect(table_, &QTableWidget::itemSelectionChanged, this, [this]() { updateButtons(); });

		auto *foot = new QLabel(u8(d->footer), this);
		foot->setStyleSheet(QStringLiteral("QLabel{color:#7d8896;}"));
		root->addWidget(foot);

		timer_ = new QTimer(this);
		connect(timer_, &QTimer::timeout, this, [this]() { refresh(); });
		timer_->start(700);
		refresh();
		resize(720, 560);
		showTab(d->start_tab);
	}

	void showTab(int t)
	{
		tabs_->setCurrentIndex(t >= 1 ? 1 : 0);
		if (t == 2)
			QTimer::singleShot(1500, this, [this]() {
				refresh();
				table_->selectRow(0);
				edit();
			});
	}

private:
	QString value(const QString &key) override
	{
		static char buf[65536]; /* los subtitulos de un clip de 3 min caben de sobra */
		buf[0] = 0;
		if (get_)
			get_(key.toUtf8().constData(), buf, (int)sizeof(buf), data_);
		return QString::fromUtf8(buf);
	}
	void setValue(const QString &key, const QString &v) override
	{
		if (set_)
			set_(key.toUtf8().constData(), v.toUtf8().constData(), data_);
	}
	void call(const char *a, const QString &arg)
	{
		if (act_)
			act_(a, arg.toUtf8().constData(), data_);
	}
	QString selected(int col)
	{
		int r = table_->currentRow();
		if (r < 0 || r >= (int)rowsData_.size())
			return QString();
		const QStringList &l = rowsData_[r];
		return col < l.size() ? l[col] : QString();
	}
	void edit()
	{
		QString id = selected(0);
		if (id.isEmpty() || selected(5) != QStringLiteral("1"))
			return;
		if (edit_)
			edit_->close();
		edit_ = new EditDialog(
			this, id, editFields_, editText_,
			[this, id](const QString &k) { return value(QStringLiteral("clip:%1:%2").arg(id, k)); },
			[this](const QString &p) {
				call("editar", p);
				refresh();
				table_->selectRow(0);
			});
		edit_->show();
		al_frente(edit_);
	}
	void updateButtons()
	{
		editBtn_->setEnabled(selected(5) == QStringLiteral("1"));
		openBtn_->setEnabled(!selected(4).isEmpty());
		redoBtn_->setEnabled(!selected(0).isEmpty());
		cancelBtn_->setEnabled(!selected(0).isEmpty());
	}

	void refresh()
	{
		if (!rows_ || !isVisible())
			return;
		static char buf[65536];
		buf[0] = 0;
		rows_(buf, (int)sizeof(buf), data_);
		std::vector<QStringList> rows;
		for (const QString &line : QString::fromUtf8(buf).split(QLatin1Char('\n'), Qt::SkipEmptyParts))
			rows.push_back(line.split(QLatin1Char('\t')));
		QString selId = selected(0);
		table_->setRowCount((int)rows.size());
		for (int r = 0; r < (int)rows.size(); r++) {
			const QStringList &l = rows[r];
			auto set = [&](int c, const QString &t) {
				QTableWidgetItem *it = table_->item(r, c);
				if (!it) {
					it = new QTableWidgetItem();
					table_->setItem(r, c, it);
				}
				if (it->text() != t)
					it->setText(t);
			};
			set(0, l.value(1));
			set(1, l.value(2));
			auto *pb = qobject_cast<QProgressBar *>(table_->cellWidget(r, 2));
			if (!pb) {
				pb = new QProgressBar();
				pb->setRange(0, 100);
				pb->setTextVisible(true);
				table_->setCellWidget(r, 2, pb);
			}
			pb->setValue(l.value(3).toInt());
			if (!selId.isEmpty() && l.value(0) == selId && table_->currentRow() != r)
				table_->selectRow(r);
		}
		rowsData_ = rows;
		empty_->setVisible(rows.empty());
		updateButtons();
	}

	QTabWidget *tabs_;
	QTableWidget *table_;
	QLabel *empty_;
	QPushButton *openBtn_, *editBtn_, *redoBtn_, *cancelBtn_;
	QPointer<EditDialog> edit_;
	std::vector<Field> editFields_;
	QStringList editText_;
	QTimer *timer_;
	std::vector<Field> fields_;
	std::vector<QStringList> rowsData_;
	QString fileTitle_, fileFilter_;
	int (*get_)(const char *, char *, int, void *) = nullptr;
	void (*set_)(const char *, const char *, void *) = nullptr;
	int (*rows_)(char *, int, void *) = nullptr;
	void (*act_)(const char *, const char *, void *) = nullptr;
	void *data_ = nullptr;
};

QPointer<PanelDialog> g_panel;

} // namespace

extern "C" int ct_panel_qt_show(int abi, void *parent, const struct ct_panel_desc *d)
{
	if (abi != CT_GUIDE_ABI || !d)
		return 0;
	if (g_panel) {
		g_panel->showTab(d->start_tab);
		g_panel->raise();
		g_panel->activateWindow();
		return 1;
	}
	g_panel = new PanelDialog(static_cast<QWidget *>(parent), d);
	g_panel->show();
	al_frente(g_panel);
	return 1;
}
