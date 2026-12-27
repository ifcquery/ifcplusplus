/* -*-c++-*- IfcQuery www.ifcquery.com
*
MIT License

Copyright (c) 2026 Fabian Gerold

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
*/

#pragma once

#include <QWidget>
#include <ifcpp/model/StatusCallback.h>

class QPlainTextEdit;
class QToolButton;

/*\brief Class LogWidget: the log with the messages of the program, for example of loading files. It is opened and closed with a text button in the status bar.
  While it is closed, the button shows the number of new messages, red if there is an error, and orange if there is a warning */
class LogWidget : public QWidget
{
	Q_OBJECT

public:
	explicit LogWidget( QWidget* parent = nullptr );

	void addMessage( StatusCallback::MessageType type, const QString& text );

	//\brief The button for the status bar. It is checked while the log is open
	QToolButton* getButton() { return m_button; }

private:
	void updateButton();

	QPlainTextEdit*	m_text;
	QToolButton*	m_button;
	int				m_num_new = 0;				// messages since the log has been closed
	int				m_new_severity = 0;			// 0: messages, 1: warnings, 2: errors
};
